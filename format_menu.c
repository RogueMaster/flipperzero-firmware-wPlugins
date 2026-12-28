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

typedef struct {
    uint8_t format; // Index into all_formats. For a brand row, the brand's first format
    bool is_favorite; // Row in the favorite section at the top of the brand list
} FormatMenuRow;

typedef struct {
    uint8_t order[FORMAT_NUM]; // Formats sorted by brand, then by name
    bool favorite[FORMAT_NUM];
    FormatMenuRow rows[FORMAT_NUM * 2];
    size_t row_count;
    size_t position;
    size_t window; // First visible row
    const char* brand; // NULL while the brand list is shown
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

// In the brand list, only the favorite rows stand for one exact format
static bool row_is_format(const FormatMenuModel* model, const FormatMenuRow* row) {
    return model->brand || row->is_favorite;
}

static char row_section(const FormatMenuRow* row) {
    if(row->is_favorite) return SECTION_FAVORITE;
    char letter = all_formats[row->format].manufacturer[0];
    return (letter >= 'a' && letter <= 'z') ? letter - 'a' + 'A' : letter;
}

static void format_menu_build_rows(FormatMenuModel* model) {
    model->row_count = 0;
    if(model->brand) {
        for(size_t i = 0; i < FORMAT_NUM; i++) {
            uint8_t format = model->order[i];
            if(strcmp(all_formats[format].manufacturer, model->brand) == 0) {
                model->rows[model->row_count++] = (FormatMenuRow){format, false};
            }
        }
        return;
    }
    for(size_t i = 0; i < FORMAT_NUM; i++) {
        uint8_t format = model->order[i];
        if(model->favorite[format]) {
            model->rows[model->row_count++] = (FormatMenuRow){format, true};
        }
    }
    for(size_t i = 0; i < FORMAT_NUM; i++) {
        if(i == 0 || !same_brand(model->order[i], model->order[i - 1])) {
            model->rows[model->row_count++] = (FormatMenuRow){model->order[i], false};
        }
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

static void format_menu_open_brand(FormatMenuModel* model, uint8_t format) {
    model->brand = all_formats[format].manufacturer;
    format_menu_build_rows(model);
    format_menu_move_to(model, 0);
}

// Leave the format list with the cursor on the brand it belongs to
static void format_menu_close_brand(FormatMenuModel* model) {
    const char* brand = model->brand;
    model->brand = NULL;
    format_menu_build_rows(model);
    for(size_t i = 0; i < model->row_count; i++) {
        const FormatMenuRow* row = &model->rows[i];
        if(!row->is_favorite && strcmp(all_formats[row->format].manufacturer, brand) == 0) {
            format_menu_move_to(model, i);
            break;
        }
    }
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
    if(model->brand) return;
    size_t target = format_menu_find_section(model, forward);
    model->window = target; // Show as much of the letter as possible
    format_menu_move_to(model, target);
}

static bool format_menu_toggle_favorite(FormatMenuModel* model) {
    const FormatMenuRow row = model->rows[model->position];
    if(!row_is_format(model, &row)) return false;
    model->favorite[row.format] = !model->favorite[row.format];
    format_menu_build_rows(model);
    // Stay on the same row, or on its neighbor if it just left the favorite section
    size_t target = model->position < model->row_count ? model->position : model->row_count - 1;
    for(size_t i = 0; i < model->row_count; i++) {
        if(model->rows[i].format == row.format && model->rows[i].is_favorite == row.is_favorite) {
            target = i;
            break;
        }
    }
    format_menu_move_to(model, target);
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

static void draw_footer(Canvas* canvas, const FormatMenuModel* model) {
    const FormatMenuRow* row = &model->rows[model->position];
    canvas_draw_line(canvas, 0, 53, 127, 53);

    if(!model->brand) {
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
    }
}

static void format_menu_draw_callback(Canvas* canvas, void* _model) {
    const FormatMenuModel* model = _model;
    FuriString* label = furi_string_alloc();
    canvas_clear(canvas);
    canvas_set_bitmap_mode(canvas, true);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, model->brand ? model->brand : "Select Brand");
    canvas_set_font(canvas, FontSecondary);

    for(size_t i = 0; i < VISIBLE_ROWS && model->window + i < model->row_count; i++) {
        const size_t index = model->window + i;
        const FormatMenuRow* row = &model->rows[index];
        const KeyFormat* format = &all_formats[row->format];
        const int32_t y = ROWS_TOP + i * ROW_HEIGHT;

        if(index == model->position) {
            elements_slightly_rounded_box(canvas, 0, y, ROW_WIDTH, ROW_HEIGHT);
            canvas_set_color(canvas, ColorWhite);
        }
        if(model->brand) {
            furi_string_set(label, format->format_name);
        } else if(row->is_favorite) {
            furi_string_printf(label, "%s %s", format->manufacturer, format->format_name);
        } else {
            furi_string_set(label, format->manufacturer);
        }
        elements_string_fit_width(canvas, label, HEART_X - 6);
        canvas_draw_str(canvas, 4, y + 8, furi_string_get_cstr(label));
        if(row_is_format(model, row) && model->favorite[row->format]) {
            canvas_draw_icon(canvas, HEART_X, y + 2, &I_heart);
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
                    format_menu_open_brand(model, row.format);
                }
                consumed = true;
            } else if(event->key == InputKeyOk && event->type == InputTypeLong) {
                save = format_menu_toggle_favorite(model);
                memcpy(favorite, model->favorite, sizeof(favorite));
                consumed = true;
            } else if(event->key == InputKeyBack && is_short && model->brand) {
                format_menu_close_brand(model);
                consumed = true;
            }
        },
        true);

    if(save) format_menu_save_favorites(favorite);
    if(selected && menu->callback) menu->callback(menu->context, format_index);
    return consumed;
}

// Always reopen on the brand list, with the cursor where it was last used
static void format_menu_enter_callback(void* context) {
    FormatMenu* menu = context;
    with_view_model(
        menu->view,
        FormatMenuModel * model,
        {
            if(model->brand) format_menu_close_brand(model);
        },
        true);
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
    view_set_enter_callback(menu->view, format_menu_enter_callback);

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
            format_menu_build_rows(model);
            format_menu_move_to(model, 0);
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
