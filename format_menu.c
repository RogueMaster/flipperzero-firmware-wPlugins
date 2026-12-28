#include "format_menu.h"
#include "key_copier_icons.h"
#include "key_formats.h"
#include <flipper_format.h>
#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include <storage/storage.h>
#include <string.h>

#define FAVORITES_PATH     APP_DATA_PATH("favorites.conf")
#define FAVORITES_FILETYPE "Flipper Key Copier Favorites"
#define FAVORITES_VERSION  1
#define FAVORITES_KEY      "Favorite"

#define VISIBLE_ROWS     4
#define ROW_HEIGHT       10
#define ROWS_TOP         12
#define ROW_WIDTH        123
#define HEART_X          113
#define HEART_WIDTH      7
#define SECTION_FAVORITE '*'
#define MAX_DIPS         16

typedef enum {
    PageBrands, // Favorites, then every brand
    PageBrand, // Formats of one brand
    PageSides, // Finder question 1
    PageDips, // Finder question 2
    PageMatches, // Formats that fit both answers
} FormatMenuPage;

typedef struct {
    uint8_t format; // Index into all_formats. For a brand row, the brand's first format
    bool is_favorite; // Row in the favorite section at the top of the brand list
    uint8_t answer; // Number of sides or dips, for the finder's questions
} FormatMenuRow;

typedef struct {
    uint8_t order[FORMAT_NUM]; // Formats sorted by brand, then by name
    bool favorite[FORMAT_NUM];
    FormatMenuRow rows[FORMAT_NUM * 2];
    size_t row_count;
    size_t position;
    size_t window; // First visible row
    FormatMenuPage page;
    const char* brand; // For PageBrand
    uint8_t sides; // Finder answers
    uint8_t dips;
    FormatMenuRow brands_row; // Where the brand list was left when the finder opened
} FormatMenuModel;

struct FormatMenu {
    View* view;
    FormatMenuCallback callback;
    void* context;
};

static bool same_brand(uint8_t a, uint8_t b) {
    return strcmp(all_formats[a].manufacturer, all_formats[b].manufacturer) == 0;
}

static int compare_formats(uint8_t a, uint8_t b) {
    int result = strcasecmp(all_formats[a].manufacturer, all_formats[b].manufacturer);
    return result ? result : strcasecmp(all_formats[a].format_name, all_formats[b].format_name);
}

static void format_menu_sort(FormatMenuModel* model) {
    for(size_t i = 0; i < FORMAT_NUM; i++) {
        size_t j = i;
        while(j > 0 && compare_formats(i, model->order[j - 1]) < 0) {
            model->order[j] = model->order[j - 1];
            j--;
        }
        model->order[j] = i;
    }
}

// Rows that stand for one exact format, as opposed to a brand or an answer
static bool row_is_format(const FormatMenuModel* model, const FormatMenuRow* row) {
    return model->page == PageBrand || model->page == PageMatches ||
           (model->page == PageBrands && row->is_favorite);
}

static uint8_t format_sides(uint8_t format) {
    return all_formats[format].sides == 2 ? 2 : 1;
}

static size_t count_matches(uint8_t sides, uint8_t dips) {
    size_t count = 0;
    for(size_t i = 0; i < FORMAT_NUM; i++) {
        if(format_sides(i) == sides && all_formats[i].pin_num == dips) count++;
    }
    return count;
}

static char row_section(const FormatMenuRow* row) {
    if(row->is_favorite) return SECTION_FAVORITE;
    char letter = all_formats[row->format].manufacturer[0];
    return (letter >= 'a' && letter <= 'z') ? letter - 'a' + 'A' : letter;
}

static void format_menu_add_row(FormatMenuModel* model, FormatMenuRow row) {
    model->rows[model->row_count++] = row;
}

static void format_menu_build_rows(FormatMenuModel* model) {
    model->row_count = 0;
    if(model->page == PageSides) {
        format_menu_add_row(model, (FormatMenuRow){.answer = 1});
        format_menu_add_row(model, (FormatMenuRow){.answer = 2});
        return;
    }
    if(model->page == PageDips) {
        for(uint8_t dips = 1; dips <= MAX_DIPS; dips++) {
            if(count_matches(model->sides, dips)) {
                format_menu_add_row(model, (FormatMenuRow){.answer = dips});
            }
        }
        return;
    }
    if(model->page == PageBrands) {
        for(size_t i = 0; i < FORMAT_NUM; i++) {
            uint8_t format = model->order[i];
            if(model->favorite[format]) {
                format_menu_add_row(model, (FormatMenuRow){.format = format, .is_favorite = true});
            }
        }
    }
    for(size_t i = 0; i < FORMAT_NUM; i++) {
        uint8_t format = model->order[i];
        bool shown = false;
        if(model->page == PageBrands) {
            shown = i == 0 || !same_brand(format, model->order[i - 1]);
        } else if(model->page == PageBrand) {
            shown = strcmp(all_formats[format].manufacturer, model->brand) == 0;
        } else {
            shown = format_sides(format) == model->sides &&
                    all_formats[format].pin_num == model->dips;
        }
        if(shown) format_menu_add_row(model, (FormatMenuRow){.format = format});
    }
}

static void format_menu_move_to(FormatMenuModel* model, size_t position) {
    model->position = position;
    if(position < model->window) {
        model->window = position;
    } else if(position >= model->window + VISIBLE_ROWS) {
        model->window = position - VISIBLE_ROWS + 1;
    }
    size_t last_window = model->row_count > VISIBLE_ROWS ? model->row_count - VISIBLE_ROWS : 0;
    if(model->window > last_window) model->window = last_window;
}

// Move to the row that matches, or keep the position if it is gone
static void format_menu_move_to_row(FormatMenuModel* model, FormatMenuRow row) {
    size_t target = model->position < model->row_count ? model->position : model->row_count - 1;
    for(size_t i = 0; i < model->row_count; i++) {
        const FormatMenuRow* other = &model->rows[i];
        if(other->format == row.format && other->is_favorite == row.is_favorite &&
           other->answer == row.answer) {
            target = i;
            break;
        }
    }
    format_menu_move_to(model, target);
}

static void format_menu_open_page(FormatMenuModel* model, FormatMenuPage page) {
    model->page = page;
    format_menu_build_rows(model);
    format_menu_move_to(model, 0);
}

// Open the page behind a row that is not a format itself
static void format_menu_open_row(FormatMenuModel* model, const FormatMenuRow* row) {
    if(model->page == PageBrands) {
        model->brand = all_formats[row->format].manufacturer;
        format_menu_open_page(model, PageBrand);
    } else if(model->page == PageSides) {
        model->sides = row->answer;
        format_menu_open_page(model, PageDips);
    } else if(model->page == PageDips) {
        model->dips = row->answer;
        format_menu_open_page(model, PageMatches);
    }
}

// Go back one page with the cursor on the row that led here. False on a first page
static bool format_menu_close_page(FormatMenuModel* model) {
    if(model->page == PageBrand) {
        // The first row of a brand's page is also the format its brand row uses
        FormatMenuRow row = {.format = model->rows[0].format};
        format_menu_open_page(model, PageBrands);
        format_menu_move_to_row(model, row);
    } else if(model->page == PageDips) {
        format_menu_open_page(model, PageSides);
        format_menu_move_to_row(model, (FormatMenuRow){.answer = model->sides});
    } else if(model->page == PageMatches) {
        format_menu_open_page(model, PageDips);
        format_menu_move_to_row(model, (FormatMenuRow){.answer = model->dips});
    } else {
        return false;
    }
    return true;
}

// First row of the letter after or before the current one, wrapping around
static size_t format_menu_find_section(const FormatMenuModel* model, bool forward) {
    const char current = row_section(&model->rows[model->position]);
    size_t i = model->position;
    do {
        i = (i + (forward ? 1 : model->row_count - 1)) % model->row_count;
        if(i == model->position) return i;
    } while(row_section(&model->rows[i]) == current);
    while(i > 0 && row_section(&model->rows[i - 1]) == row_section(&model->rows[i])) {
        i--;
    }
    return i;
}

static void format_menu_jump(FormatMenuModel* model, bool forward) {
    if(model->page != PageBrands) return;
    size_t target = format_menu_find_section(model, forward);
    model->window = target; // Show as much of the letter as possible
    format_menu_move_to(model, target);
}

static bool format_menu_toggle_favorite(FormatMenuModel* model) {
    const FormatMenuRow row = model->rows[model->position];
    if(!row_is_format(model, &row)) return false;
    model->favorite[row.format] = !model->favorite[row.format];
    format_menu_build_rows(model);
    // Stays on the same row, or on its neighbor if it just left the favorite section
    format_menu_move_to_row(model, row);
    return true;
}

static void format_menu_load_favorites(bool* favorite) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* value = furi_string_alloc();
    uint32_t version = 0;
    if(flipper_format_file_open_existing(file, FAVORITES_PATH) &&
       flipper_format_read_header(file, value, &version) &&
       furi_string_equal_str(value, FAVORITES_FILETYPE) && version == FAVORITES_VERSION) {
        while(flipper_format_read_string(file, FAVORITES_KEY, value)) {
            for(size_t i = 0; i < FORMAT_NUM; i++) {
                if(furi_string_equal_str(value, all_formats[i].format_name)) favorite[i] = true;
            }
        }
    }
    furi_string_free(value);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void format_menu_save_favorites(const bool* favorite) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool saved = flipper_format_file_open_always(file, FAVORITES_PATH) &&
                 flipper_format_write_header_cstr(file, FAVORITES_FILETYPE, FAVORITES_VERSION);
    for(size_t i = 0; saved && i < FORMAT_NUM; i++) {
        if(favorite[i]) {
            saved =
                flipper_format_write_string_cstr(file, FAVORITES_KEY, all_formats[i].format_name);
        }
    }
    if(!saved) FURI_LOG_E("FormatMenu", "Could not save favorites");
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void draw_section_label(Canvas* canvas, int32_t x, Align align, char section) {
    if(section == SECTION_FAVORITE) {
        canvas_draw_icon(canvas, align == AlignRight ? x - HEART_WIDTH : x, 56, &I_heart);
    } else {
        const char text[2] = {section, '\0'};
        canvas_draw_str_aligned(canvas, x, 62, align, AlignBottom, text);
    }
}

static void draw_footer_text(Canvas* canvas, const char* text) {
    canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, text);
}

static void format_menu_get_title(const FormatMenuModel* model, FuriString* title) {
    if(model->page == PageBrand) {
        furi_string_set(title, model->brand);
    } else if(model->page == PageSides) {
        furi_string_set(title, "How Many Sides?");
    } else if(model->page == PageDips) {
        furi_string_set(title, "How Many Dips?");
    } else if(model->page == PageMatches) {
        furi_string_printf(title, "%u-Sided, %u Dips", model->sides, model->dips);
    } else {
        furi_string_set(title, "Select Brand");
    }
}

static void format_menu_get_label(
    const FormatMenuModel* model,
    const FormatMenuRow* row,
    FuriString* label) {
    const KeyFormat* format = &all_formats[row->format];
    if(model->page == PageSides) {
        furi_string_set(label, row->answer == 2 ? "Two sided" : "One sided");
    } else if(model->page == PageDips) {
        furi_string_printf(label, "%u dips", row->answer);
    } else if(model->page == PageBrand) {
        furi_string_set(label, format->format_name);
    } else if(row_is_format(model, row)) {
        furi_string_printf(label, "%s %s", format->manufacturer, format->format_name);
    } else {
        furi_string_set(label, format->manufacturer);
    }
}

static void draw_footer(Canvas* canvas, const FormatMenuModel* model) {
    const FormatMenuRow* row = &model->rows[model->position];
    canvas_draw_line(canvas, 0, 53, 127, 53);

    if(model->page == PageBrands) {
        size_t previous = format_menu_find_section(model, false);
        size_t next = format_menu_find_section(model, true);
        // Filled arrows in the bottom corners, one column at a time from the tip
        for(int32_t i = 0; i < 4; i++) {
            canvas_draw_line(canvas, i, 58 - i, i, 58 + i);
            canvas_draw_line(canvas, 127 - i, 58 - i, 127 - i, 58 + i);
        }
        draw_section_label(canvas, 7, AlignLeft, row_section(&model->rows[previous]));
        draw_section_label(canvas, 121, AlignRight, row_section(&model->rows[next]));
    }

    if(row_is_format(model, row)) {
        const char* hint = model->favorite[row->format] ? "Hold OK to remove" : "Hold OK to add";
        int32_t text_width = canvas_string_width(canvas, hint);
        int32_t x = (128 - text_width - 3 - HEART_WIDTH) / 2;
        canvas_draw_str(canvas, x, 62, hint);
        canvas_draw_icon(canvas, x + text_width + 3, 56, &I_heart);
    } else if(model->page == PageSides) {
        draw_footer_text(canvas, "Cuts on one edge or both?");
    } else if(model->page == PageDips) {
        // A pin at the shallowest depth leaves a flat spot instead of a dip
        draw_footer_text(
            canvas, model->sides == 2 ? "One edge, with flat spots" : "Count flat spots too");
    }
}

static void format_menu_draw_callback(Canvas* canvas, void* _model) {
    const FormatMenuModel* model = _model;
    FuriString* label = furi_string_alloc();
    canvas_clear(canvas);
    canvas_set_bitmap_mode(canvas, true);

    canvas_set_font(canvas, FontPrimary);
    format_menu_get_title(model, label);
    canvas_draw_str(canvas, 2, 9, furi_string_get_cstr(label));
    canvas_set_font(canvas, FontSecondary);

    for(size_t i = 0; i < VISIBLE_ROWS && model->window + i < model->row_count; i++) {
        const size_t index = model->window + i;
        const FormatMenuRow* row = &model->rows[index];
        const int32_t y = ROWS_TOP + i * ROW_HEIGHT;

        if(index == model->position) {
            elements_slightly_rounded_box(canvas, 0, y, ROW_WIDTH, ROW_HEIGHT);
            canvas_set_color(canvas, ColorWhite);
        }
        format_menu_get_label(model, row, label);
        elements_string_fit_width(canvas, label, HEART_X - 6);
        canvas_draw_str(canvas, 4, y + 8, furi_string_get_cstr(label));
        if(row_is_format(model, row) && model->favorite[row->format]) {
            canvas_draw_icon(canvas, HEART_X, y + 2, &I_heart);
        } else if(model->page == PageDips) {
            const size_t count = count_matches(model->sides, row->answer);
            furi_string_printf(label, "%zu format%s", count, count == 1 ? "" : "s");
            canvas_draw_str_aligned(
                canvas, ROW_WIDTH - 4, y + 8, AlignRight, AlignBottom, furi_string_get_cstr(label));
        }
        canvas_set_color(canvas, ColorBlack);
    }

    if(model->row_count > VISIBLE_ROWS) {
        elements_scrollbar_pos(
            canvas, 128, ROWS_TOP, VISIBLE_ROWS * ROW_HEIGHT, model->position, model->row_count);
    }
    draw_footer(canvas, model);
    furi_string_free(label);
}

static bool format_menu_input_callback(InputEvent* event, void* context) {
    FormatMenu* menu = context;
    const bool is_short = event->type == InputTypeShort;
    const bool is_move = is_short || event->type == InputTypeRepeat;
    bool consumed = false;
    bool selected = false;
    bool save = false;
    uint32_t format_index = 0;
    bool favorite[FORMAT_NUM];

    with_view_model(
        menu->view,
        FormatMenuModel * model,
        {
            const FormatMenuRow row = model->rows[model->position];
            if(event->key == InputKeyUp && is_move) {
                format_menu_move_to(
                    model, (model->position + model->row_count - 1) % model->row_count);
                consumed = true;
            } else if(event->key == InputKeyDown && is_move) {
                format_menu_move_to(model, (model->position + 1) % model->row_count);
                consumed = true;
            } else if((event->key == InputKeyLeft || event->key == InputKeyRight) && is_move) {
                format_menu_jump(model, event->key == InputKeyRight);
                consumed = true;
            } else if(event->key == InputKeyOk && is_short) {
                if(row_is_format(model, &row)) {
                    format_index = row.format;
                    selected = true;
                } else {
                    format_menu_open_row(model, &row);
                }
                consumed = true;
            } else if(event->key == InputKeyOk && event->type == InputTypeLong) {
                save = format_menu_toggle_favorite(model);
                memcpy(favorite, model->favorite, sizeof(favorite));
                consumed = true;
            } else if(event->key == InputKeyBack && is_short) {
                consumed = format_menu_close_page(model);
            }
        },
        true);

    if(save) format_menu_save_favorites(favorite);
    if(selected && menu->callback) menu->callback(menu->context, format_index);
    return consumed;
}

static bool page_is_finder(FormatMenuPage page) {
    return page == PageSides || page == PageDips || page == PageMatches;
}

// The brand list reopens with the cursor where it was last used
void format_menu_show_brands(FormatMenu* menu) {
    furi_check(menu);
    with_view_model(
        menu->view,
        FormatMenuModel * model,
        {
            if(page_is_finder(model->page)) {
                format_menu_open_page(model, PageBrands);
                format_menu_move_to_row(model, model->brands_row);
            } else {
                format_menu_close_page(model);
            }
        },
        true);
}

// The finder always starts from its first question
void format_menu_show_finder(FormatMenu* menu) {
    furi_check(menu);
    with_view_model(
        menu->view,
        FormatMenuModel * model,
        {
            if(!page_is_finder(model->page)) {
                format_menu_close_page(model);
                model->brands_row = model->rows[model->position];
            }
            format_menu_open_page(model, PageSides);
        },
        true);
}

bool format_menu_is_finder(FormatMenu* menu) {
    furi_check(menu);
    bool result = false;
    with_view_model(
        menu->view, FormatMenuModel * model, { result = page_is_finder(model->page); }, false);
    return result;
}

FormatMenu* format_menu_alloc(void) {
    FormatMenu* menu = malloc(sizeof(FormatMenu));
    menu->callback = NULL;
    menu->context = NULL;
    menu->view = view_alloc();
    view_set_context(menu->view, menu);
    view_allocate_model(menu->view, ViewModelTypeLocking, sizeof(FormatMenuModel));
    view_set_draw_callback(menu->view, format_menu_draw_callback);
    view_set_input_callback(menu->view, format_menu_input_callback);

    bool favorite[FORMAT_NUM] = {false};
    format_menu_load_favorites(favorite);
    with_view_model(
        menu->view,
        FormatMenuModel * model,
        {
            memcpy(model->favorite, favorite, sizeof(favorite));
            model->brand = NULL;
            model->window = 0;
            format_menu_sort(model);
            format_menu_open_page(model, PageBrands);
        },
        false);
    return menu;
}

void format_menu_free(FormatMenu* menu) {
    furi_check(menu);
    view_free(menu->view);
    free(menu);
}

View* format_menu_get_view(FormatMenu* menu) {
    furi_check(menu);
    return menu->view;
}

void format_menu_set_callback(FormatMenu* menu, FormatMenuCallback callback, void* context) {
    furi_check(menu);
    menu->callback = callback;
    menu->context = context;
}
