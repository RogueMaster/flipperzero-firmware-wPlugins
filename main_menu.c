#include "main_menu.h"
#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>

#define MAX_ITEMS    8
#define VISIBLE_ROWS 3
#define ROW_HEIGHT   16
#define ROWS_TOP     16
#define ROW_WIDTH    123
#define TEXT_MARGIN  6

typedef struct {
    const char* label;
    const char* value; // NULL when the row only has a label
    uint32_t index;
} MainMenuItem;

typedef struct {
    const char* header;
    MainMenuItem items[MAX_ITEMS];
    size_t item_count;
    size_t position;
    size_t window; // First visible row
} MainMenuModel;

struct MainMenu {
    View* view;
    MainMenuCallback callback;
    void* context;
};

static void main_menu_draw_callback(Canvas* canvas, void* _model) {
    const MainMenuModel* model = _model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 11, model->header);
    canvas_set_font(canvas, FontSecondary);

    for(size_t i = 0; i < VISIBLE_ROWS && model->window + i < model->item_count; i++) {
        const MainMenuItem* item = &model->items[model->window + i];
        const int32_t y = ROWS_TOP + i * ROW_HEIGHT;
        if(model->window + i == model->position) {
            elements_slightly_rounded_box(canvas, 0, y + 1, ROW_WIDTH, ROW_HEIGHT - 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, TEXT_MARGIN, y + 12, item->label);
        if(item->value) {
            canvas_draw_str_aligned(
                canvas, ROW_WIDTH - TEXT_MARGIN, y + 12, AlignRight, AlignBottom, item->value);
        }
        canvas_set_color(canvas, ColorBlack);
    }
    elements_scrollbar(canvas, model->position, model->item_count);
}

// Like the firmware's Submenu, keep a neighbor of the selected row in view
static void main_menu_move_to(MainMenuModel* model, size_t position) {
    model->position = position;
    const size_t last_window =
        model->item_count > VISIBLE_ROWS ? model->item_count - VISIBLE_ROWS : 0;
    if(position <= model->window) {
        model->window = position > 0 ? position - 1 : 0;
    } else if(position >= model->window + VISIBLE_ROWS - 1) {
        model->window = position - VISIBLE_ROWS + 2;
    }
    if(model->window > last_window) model->window = last_window;
}

static bool main_menu_input_callback(InputEvent* event, void* context) {
    MainMenu* menu = context;
    const bool is_short = event->type == InputTypeShort;
    const bool is_move = is_short || event->type == InputTypeRepeat;

    if(event->key == InputKeyOk && is_short) {
        uint32_t index = 0;
        with_view_model(
            menu->view,
            MainMenuModel * model,
            { index = model->items[model->position].index; },
            false);
        menu->callback(menu->context, index);
        return true;
    }
    if((event->key == InputKeyUp || event->key == InputKeyDown) && is_move) {
        const bool down = event->key == InputKeyDown;
        with_view_model(
            menu->view,
            MainMenuModel * model,
            {
                const size_t step = down ? 1 : model->item_count - 1;
                main_menu_move_to(model, (model->position + step) % model->item_count);
            },
            true);
        return true;
    }
    return false;
}

MainMenu* main_menu_alloc(const char* header, MainMenuCallback callback, void* context) {
    MainMenu* menu = malloc(sizeof(MainMenu));
    menu->callback = callback;
    menu->context = context;
    menu->view = view_alloc();
    view_set_context(menu->view, menu);
    view_allocate_model(menu->view, ViewModelTypeLocking, sizeof(MainMenuModel));
    view_set_draw_callback(menu->view, main_menu_draw_callback);
    view_set_input_callback(menu->view, main_menu_input_callback);
    with_view_model(
        menu->view,
        MainMenuModel * model,
        {
            model->header = header;
            model->item_count = 0;
            model->position = 0;
            model->window = 0;
        },
        false);
    return menu;
}

void main_menu_free(MainMenu* menu) {
    furi_check(menu);
    view_free(menu->view);
    free(menu);
}

View* main_menu_get_view(MainMenu* menu) {
    furi_check(menu);
    return menu->view;
}

void main_menu_add_item(MainMenu* menu, const char* label, uint32_t index) {
    furi_check(menu);
    with_view_model(
        menu->view,
        MainMenuModel * model,
        {
            furi_check(model->item_count < MAX_ITEMS);
            MainMenuItem* item = &model->items[model->item_count++];
            item->label = label;
            item->value = NULL;
            item->index = index;
        },
        true);
}

void main_menu_set_value(MainMenu* menu, uint32_t index, const char* value) {
    furi_check(menu);
    with_view_model(
        menu->view,
        MainMenuModel * model,
        {
            for(size_t i = 0; i < model->item_count; i++) {
                if(model->items[i].index == index) model->items[i].value = value;
            }
        },
        true);
}
