#include <furi.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>

#include <stdlib.h>
#include <string.h>

#include <phrasebook_icons.h>

#include "phrasebook_data.h"
#include "phrasebook_font.h"

#define SPLASH_SCREEN_DURATION_MS 1500
#define TRANSLATION_TEXT_X        4
#define TRANSLATION_TEXT_Y        3
#define TRANSLATION_TEXT_WIDTH    120
#define TRANSLATION_TEXT_HEIGHT   61
#define TRANSLATION_LINE_HEIGHT   12
#define TRANSLATION_GROUP_SPACING 6
#define HEADER_FIRST_CHAR         32
#define HEADER_LAST_CHAR          126

/* Dispatcher IDs also define the explicit Back-navigation chain below. */
typedef enum {
    PhrasebookViewSplash,
    PhrasebookViewLanguage,
    PhrasebookViewCategory,
    PhrasebookViewPhrase,
    PhrasebookViewTranslation,
} PhrasebookView;

typedef struct {
    /* The phrase is borrowed from the active language, the definition from the shared index. */
    const Phrase* phrase;
    const PhraseDefinition* definition;
    size_t scroll_offset;
    size_t max_scroll_offset;
} PhrasebookTranslationModel;

/* Owns the GUI objects, loaded data, and the indices shared by all views. */
typedef struct {
    Gui* gui;
    uint8_t header_widths[HEADER_LAST_CHAR - HEADER_FIRST_CHAR + 1];
    size_t header_width;
    ViewDispatcher* view_dispatcher;

    Submenu* language_menu;
    Submenu* category_menu;
    Submenu* phrase_menu;
    Widget* splash_widget;
    View* translation_view;

    PhrasebookData data;
    size_t selected_language;
    size_t selected_category;
    size_t selected_phrase_position;

} PhrasebookApp;

/* ---------- Forward declarations ---------- */

static PhrasebookApp* phrasebook_app_alloc(void);
static void phrasebook_app_free(PhrasebookApp* app);

static void phrasebook_populate_language_menu(PhrasebookApp* app);
static void phrasebook_populate_category_menu(PhrasebookApp* app);
static void phrasebook_populate_phrase_menu(PhrasebookApp* app);
static void phrasebook_populate_translation_view(PhrasebookApp* app);

static void phrasebook_translation_draw_callback(Canvas* canvas, void* model);
static bool phrasebook_translation_input_callback(InputEvent* event, void* context);

static void phrasebook_language_selected(void* context, uint32_t index);
static void phrasebook_category_selected(void* context, uint32_t index);
static void phrasebook_phrase_selected(void* context, uint32_t index);

static bool phrasebook_navigation_callback(void* context);

/* ---------- Small state helpers ---------- */

static const Language* phrasebook_current_language(const PhrasebookApp* app) {
    if(app == NULL) {
        return NULL;
    }

    if(app->selected_language >= app->data.language_count) {
        return NULL;
    }

    return &app->data.languages[app->selected_language];
}

static const Phrase* phrasebook_current_phrase(const PhrasebookApp* app) {
    const Language* language = phrasebook_current_language(app);

    if(language == NULL) {
        return NULL;
    }

    return phrasebook_get_phrase_in_category(
        &app->data, language, app->selected_category, app->selected_phrase_position);
}

static size_t
    phrasebook_first_category_for_language(const PhrasebookApp* app, const Language* language) {
    for(size_t category = 0; category < app->data.category_count; category++) {
        if(phrasebook_count_phrases_in_category(&app->data, language, category) > 0) {
            return category;
        }
    }

    return 0;
}

static void phrasebook_draw_translation_line(
    Canvas* canvas,
    const char* line,
    int32_t* content_y,
    size_t scroll_offset) {
    const int32_t line_height = TRANSLATION_LINE_HEIGHT;
    const int32_t screen_y = TRANSLATION_TEXT_Y + *content_y - (int32_t)scroll_offset;

    if((screen_y > -line_height) && (screen_y < TRANSLATION_TEXT_Y + TRANSLATION_TEXT_HEIGHT)) {
        canvas_draw_str_aligned(canvas, TRANSLATION_TEXT_X, screen_y, AlignLeft, AlignTop, line);
    }

    *content_y += line_height;
}

static void phrasebook_draw_wrapped_translation_text(
    Canvas* canvas,
    const char* text,
    int32_t* content_y,
    size_t scroll_offset) {
    canvas_set_custom_u8g2_font(canvas, phrasebook_font_latin);

    FuriString* line = furi_string_alloc();
    FuriString* candidate = furi_string_alloc();
    const char* cursor = text;

    /* Break only at ASCII spaces; an over-wide single word is left for clipping. */
    while(*cursor != '\0') {
        while(*cursor == ' ') {
            cursor++;
        }

        if(*cursor == '\0') {
            break;
        }

        const char* word_start = cursor;
        while((*cursor != '\0') && (*cursor != ' ')) {
            cursor++;
        }

        const size_t word_length = (size_t)(cursor - word_start);

        if(furi_string_empty(line)) {
            furi_string_set_strn(line, word_start, word_length);
            continue;
        }

        furi_string_set(candidate, line);
        furi_string_push_back(candidate, ' ');
        furi_string_cat_printf(candidate, "%.*s", (int)word_length, word_start);

        if(canvas_string_width(canvas, furi_string_get_cstr(candidate)) > TRANSLATION_TEXT_WIDTH) {
            phrasebook_draw_translation_line(
                canvas, furi_string_get_cstr(line), content_y, scroll_offset);
            furi_string_set_strn(line, word_start, word_length);
        } else {
            furi_string_set(line, candidate);
        }
    }

    if(!furi_string_empty(line)) {
        phrasebook_draw_translation_line(
            canvas, furi_string_get_cstr(line), content_y, scroll_offset);
    }

    furi_string_free(candidate);
    furi_string_free(line);
}

static void phrasebook_translation_draw_callback(Canvas* canvas, void* context) {
    PhrasebookTranslationModel* model = context;
    furi_assert(model);

    int32_t content_y = 0;

    if((model->phrase == NULL) || (model->definition == NULL)) {
        phrasebook_draw_wrapped_translation_text(
            canvas, "Phrase unavailable", &content_y, model->scroll_offset);
    } else {
        phrasebook_draw_wrapped_translation_text(
            canvas, model->definition->english, &content_y, model->scroll_offset);
        content_y += TRANSLATION_GROUP_SPACING;

        phrasebook_draw_wrapped_translation_text(
            canvas, model->phrase->translation, &content_y, model->scroll_offset);
        content_y += TRANSLATION_GROUP_SPACING;

        phrasebook_draw_wrapped_translation_text(
            canvas, model->phrase->phonetic, &content_y, model->scroll_offset);
    }

    model->max_scroll_offset =
        content_y > TRANSLATION_TEXT_HEIGHT ? content_y - TRANSLATION_TEXT_HEIGHT : 0;

    if(model->scroll_offset > model->max_scroll_offset) {
        model->scroll_offset = model->max_scroll_offset;
    }

    if(model->max_scroll_offset > 0) {
        const size_t total_positions =
            ((model->max_scroll_offset + TRANSLATION_LINE_HEIGHT - 1) / TRANSLATION_LINE_HEIGHT) +
            1;
        const size_t current_position = model->scroll_offset == model->max_scroll_offset ?
                                            total_positions - 1 :
                                            model->scroll_offset / TRANSLATION_LINE_HEIGHT;

        elements_scrollbar_pos(canvas, 127, 0, 64, current_position, total_positions);
    }
}

static bool phrasebook_translation_input_callback(InputEvent* event, void* context) {
    PhrasebookApp* app = context;
    furi_assert(app);

    if((event->type != InputTypeShort) && (event->type != InputTypeRepeat)) {
        return false;
    }

    if((event->key == InputKeyLeft) || (event->key == InputKeyRight)) {
        const Language* language = phrasebook_current_language(app);
        if(language == NULL) {
            return false;
        }

        const size_t phrase_count =
            phrasebook_count_phrases_in_category(&app->data, language, app->selected_category);

        /* Horizontal paging stays inside the selected category and does not wrap. */
        if(event->key == InputKeyLeft) {
            if(app->selected_phrase_position > 0) {
                app->selected_phrase_position--;
                phrasebook_populate_translation_view(app);
            }
        } else if(app->selected_phrase_position + 1 < phrase_count) {
            app->selected_phrase_position++;
            phrasebook_populate_translation_view(app);
        }

        return true;
    }

    bool consumed = false;

    with_view_model(
        app->translation_view,
        PhrasebookTranslationModel * model,
        {
            if(event->key == InputKeyUp) {
                if(model->scroll_offset > TRANSLATION_LINE_HEIGHT) {
                    model->scroll_offset -= TRANSLATION_LINE_HEIGHT;
                } else {
                    model->scroll_offset = 0;
                }
                consumed = true;
            } else if(event->key == InputKeyDown) {
                const size_t next_offset = model->scroll_offset + TRANSLATION_LINE_HEIGHT;
                model->scroll_offset = next_offset < model->max_scroll_offset ?
                                           next_offset :
                                           model->max_scroll_offset;
                consumed = true;
            }
        },
        consumed);

    return consumed;
}

/* ---------- Menu-building functions ---------- */

static void phrasebook_populate_language_menu(PhrasebookApp* app) {
    furi_assert(app);

    submenu_reset(app->language_menu);

    if(app->data.language_count == 0) {
        submenu_set_header(app->language_menu, "Phrase data unavailable");
        return;
    }

    submenu_set_header(app->language_menu, "Choose language");

    for(size_t index = 0; index < app->data.language_count; index++) {
        const Language* language = &app->data.languages[index];

        submenu_add_item(
            app->language_menu,
            language->display_name,
            (uint32_t)index,
            phrasebook_language_selected,
            app);
    }

    submenu_set_selected_item(app->language_menu, (uint32_t)app->selected_language);
}
static void phrasebook_populate_category_menu(PhrasebookApp* app) {
    furi_assert(app);

    const Language* language = phrasebook_current_language(app);
    furi_assert(language);

    submenu_reset(app->category_menu);
    submenu_set_header(app->category_menu, language->display_name);

    for(size_t category = 0; category < app->data.category_count; category++) {
        /* Missing translations are allowed, so omit categories empty for this language. */
        const size_t phrase_count =
            phrasebook_count_phrases_in_category(&app->data, language, category);

        if(phrase_count == 0) {
            continue;
        }

        submenu_add_item(
            app->category_menu,
            phrasebook_category_name(&app->data, category),
            (uint32_t)category,
            phrasebook_category_selected,
            app);
    }

    submenu_set_selected_item(app->category_menu, (uint32_t)app->selected_category);
}

static void phrasebook_populate_phrase_menu(PhrasebookApp* app) {
    furi_assert(app);

    const Language* language = phrasebook_current_language(app);
    furi_assert(language);

    submenu_reset(app->phrase_menu);

    /* Reserve the suffix first. The second UTF-8 boundary also leaves room for dots. */
    FuriString* code = furi_string_alloc();
    size_t suffix_width = 2 * app->header_widths[0] + app->header_widths['-' - HEADER_FIRST_CHAR];
    for(const char* p = language->code; *p; p++) {
        char ch = (*p >= 'a' && *p <= 'z') ? *p - 'a' + 'A' : *p;
        furi_string_push_back(code, ch);
        suffix_width += (ch >= HEADER_FIRST_CHAR && ch <= HEADER_LAST_CHAR) ?
                            app->header_widths[ch - HEADER_FIRST_CHAR] :
                            12;
    }

    const char* category = phrasebook_category_name(&app->data, app->selected_category);
    const char* cursor = category;
    const char* ellipsis_end = category;
    size_t width = suffix_width;
    size_t dots_width = 3 * app->header_widths['.' - HEADER_FIRST_CHAR];
    while(*cursor) {
        unsigned char ch = *cursor;
        /* Allow a full font cell for characters outside the printable ASCII table. */
        width += (ch >= HEADER_FIRST_CHAR && ch <= HEADER_LAST_CHAR) ?
                     app->header_widths[ch - HEADER_FIRST_CHAR] :
                     12;
        if(width > app->header_width) break;
        do {
            cursor++;
        } while(((unsigned char)*cursor & 0xC0) == 0x80);
        if(width + dots_width <= app->header_width) ellipsis_end = cursor;
    }

    FuriString* header = furi_string_alloc();
    if(!*cursor) {
        furi_string_cat_printf(header, "%s - ", category);
    } else if(suffix_width + dots_width <= app->header_width) {
        furi_string_cat_printf(header, "%.*s... - ", (int)(ellipsis_end - category), category);
    }
    furi_string_cat(header, code);
    submenu_set_header(app->phrase_menu, furi_string_get_cstr(header));
    furi_string_free(header);
    furi_string_free(code);

    const size_t phrase_count =
        phrasebook_count_phrases_in_category(&app->data, language, app->selected_category);

    for(size_t category_position = 0; category_position < phrase_count; category_position++) {
        const Phrase* phrase = phrasebook_get_phrase_in_category(
            &app->data, language, app->selected_category, category_position);

        if(phrase == NULL) {
            continue;
        }

        const PhraseDefinition* definition = phrasebook_get_definition(&app->data, phrase);
        if(definition == NULL) {
            continue;
        }

        submenu_add_item(
            app->phrase_menu,
            definition->english,
            (uint32_t)category_position,
            phrasebook_phrase_selected,
            app);
    }

    submenu_set_selected_item(app->phrase_menu, (uint32_t)app->selected_phrase_position);
}

static void phrasebook_populate_translation_view(PhrasebookApp* app) {
    furi_assert(app);

    const Phrase* phrase = phrasebook_current_phrase(app);
    const PhraseDefinition* definition = phrasebook_get_definition(&app->data, phrase);

    with_view_model(
        app->translation_view,
        PhrasebookTranslationModel * model,
        {
            model->phrase = phrase;
            model->definition = definition;
            model->scroll_offset = 0;
            model->max_scroll_offset = 0;
        },
        true);
}

/* ---------- Selection callbacks ---------- */

static void phrasebook_language_selected(void* context, uint32_t index) {
    PhrasebookApp* app = context;
    furi_assert(app);

    if(index >= app->data.language_count) {
        return;
    }

    /* A switch can release the previous phrase even when loading the new language fails. */
    with_view_model(
        app->translation_view,
        PhrasebookTranslationModel * model,
        {
            model->phrase = NULL;
            model->definition = NULL;
        },
        false);
    if(!phrasebook_data_load_language(&app->data, index)) {
        submenu_set_header(app->language_menu, "Translation load failed");
        return;
    }

    submenu_set_header(app->language_menu, "Choose language");
    app->selected_language = index;

    app->selected_category =
        phrasebook_first_category_for_language(app, &app->data.languages[index]);
    app->selected_phrase_position = 0;

    phrasebook_populate_category_menu(app);

    view_dispatcher_switch_to_view(app->view_dispatcher, PhrasebookViewCategory);
}

static void phrasebook_category_selected(void* context, uint32_t index) {
    PhrasebookApp* app = context;
    furi_assert(app);

    if(index >= app->data.category_count) {
        return;
    }

    app->selected_category = index;
    app->selected_phrase_position = 0;

    phrasebook_populate_phrase_menu(app);

    view_dispatcher_switch_to_view(app->view_dispatcher, PhrasebookViewPhrase);
}

static void phrasebook_phrase_selected(void* context, uint32_t index) {
    PhrasebookApp* app = context;
    furi_assert(app);

    const Language* language = phrasebook_current_language(app);

    if(language == NULL) {
        return;
    }

    const size_t phrase_count =
        phrasebook_count_phrases_in_category(&app->data, language, app->selected_category);

    if(index >= phrase_count) {
        return;
    }

    app->selected_phrase_position = index;

    phrasebook_populate_translation_view(app);

    view_dispatcher_switch_to_view(app->view_dispatcher, PhrasebookViewTranslation);
}

/* ---------- Back-button navigation ---------- */

static bool phrasebook_navigation_callback(void* context) {
    PhrasebookApp* app = context;
    furi_assert(app);

    /* Child views use previous callbacks; reaching this handler means exit. */
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

static uint32_t phrasebook_category_previous_callback(void* context) {
    UNUSED(context);
    return PhrasebookViewLanguage;
}

static uint32_t phrasebook_phrase_previous_callback(void* context) {
    UNUSED(context);
    return PhrasebookViewCategory;
}

static uint32_t phrasebook_translation_previous_callback(void* context) {
    UNUSED(context);
    return PhrasebookViewPhrase;
}

/* ---------- Allocation and initialization ---------- */

static PhrasebookApp* phrasebook_app_alloc(void) {
    PhrasebookApp* app = malloc(sizeof(PhrasebookApp));
    furi_check(app);
    memset(app, 0, sizeof(PhrasebookApp));

    app->selected_language = 0;
    app->selected_category = 0;
    app->selected_phrase_position = 0;

    /* A failed load leaves data empty; the language view then shows its error header. */
    phrasebook_data_load(&app->data);

    app->gui = furi_record_open(RECORD_GUI);
    /* Measure the submenu font once, before attaching the app views. */
    Canvas* canvas = gui_direct_draw_acquire(app->gui);
    canvas_set_font(canvas, FontPrimary);
    app->header_width = canvas_width(canvas) - 8; /* Four-pixel margins. */
    for(unsigned ch = HEADER_FIRST_CHAR; ch <= HEADER_LAST_CHAR; ch++) {
        app->header_widths[ch - HEADER_FIRST_CHAR] = canvas_glyph_width(canvas, ch);
    }
    gui_direct_draw_release(app->gui);

    app->view_dispatcher = view_dispatcher_alloc();

    app->language_menu = submenu_alloc();

    app->category_menu = submenu_alloc();

    app->phrase_menu = submenu_alloc();

    app->splash_widget = widget_alloc();

    app->translation_view = view_alloc();
    view_allocate_model(
        app->translation_view, ViewModelTypeLocking, sizeof(PhrasebookTranslationModel));
    view_set_context(app->translation_view, app);
    view_set_draw_callback(app->translation_view, phrasebook_translation_draw_callback);
    view_set_input_callback(app->translation_view, phrasebook_translation_input_callback);

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);

    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, phrasebook_navigation_callback);

    view_dispatcher_add_view(
        app->view_dispatcher, PhrasebookViewLanguage, submenu_get_view(app->language_menu));

    view_dispatcher_add_view(
        app->view_dispatcher, PhrasebookViewCategory, submenu_get_view(app->category_menu));

    view_dispatcher_add_view(
        app->view_dispatcher, PhrasebookViewPhrase, submenu_get_view(app->phrase_menu));

    view_dispatcher_add_view(
        app->view_dispatcher, PhrasebookViewSplash, widget_get_view(app->splash_widget));

    view_dispatcher_add_view(
        app->view_dispatcher, PhrasebookViewTranslation, app->translation_view);

    view_set_previous_callback(
        submenu_get_view(app->category_menu), phrasebook_category_previous_callback);

    view_set_previous_callback(
        submenu_get_view(app->phrase_menu), phrasebook_phrase_previous_callback);

    view_set_previous_callback(app->translation_view, phrasebook_translation_previous_callback);

    phrasebook_populate_language_menu(app);

    return app;
}
/* ---------- Cleanup ---------- */

static void phrasebook_app_free(PhrasebookApp* app) {
    if(app == NULL) {
        return;
    }

    /* Dispatcher entries borrow views owned by the modules, so detach them first. */
    view_dispatcher_remove_view(app->view_dispatcher, PhrasebookViewLanguage);

    view_dispatcher_remove_view(app->view_dispatcher, PhrasebookViewCategory);

    view_dispatcher_remove_view(app->view_dispatcher, PhrasebookViewPhrase);

    view_dispatcher_remove_view(app->view_dispatcher, PhrasebookViewSplash);

    view_dispatcher_remove_view(app->view_dispatcher, PhrasebookViewTranslation);

    submenu_free(app->language_menu);
    submenu_free(app->category_menu);
    submenu_free(app->phrase_menu);
    widget_free(app->splash_widget);
    view_free(app->translation_view);
    phrasebook_data_free(&app->data);

    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_GUI);

    free(app);
}

/* ---------- FAP entry point ---------- */

int32_t phrasebook_app(void* context) {
    UNUSED(context);

    PhrasebookApp* app = phrasebook_app_alloc();

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    widget_reset(app->splash_widget);

    widget_add_icon_element(app->splash_widget, 0, 0, &I_splash_screen);

    view_dispatcher_switch_to_view(app->view_dispatcher, PhrasebookViewSplash);
    furi_delay_ms(SPLASH_SCREEN_DURATION_MS);

    view_dispatcher_switch_to_view(app->view_dispatcher, PhrasebookViewLanguage);
    view_dispatcher_run(app->view_dispatcher);

    phrasebook_app_free(app);

    return 0;
}
