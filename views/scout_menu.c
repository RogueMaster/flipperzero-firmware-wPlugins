#include "scout_menu.h"

#include <furi.h>
#include <gui/elements.h>

// Bold labels in 12 px rows, four shown, more scroll. A footer takes the fourth row: its band is
// a blank row, the font's tallest glyphs (8 px, '(' or 'l', not the nominal 7) and their 2 px
// descent, and the rule needs a blank row above it too
#define SCOUT_MENU_ROW_TOP         (15)
#define SCOUT_MENU_ROW_HEIGHT      (12)
#define SCOUT_MENU_ROWS            (4)
#define SCOUT_MENU_ROWS_FOOTER     (3)
#define SCOUT_MENU_FOOTER_LINE     (52)
#define SCOUT_MENU_FOOTER_BASELINE (61)
_Static_assert(
    SCOUT_MENU_ROW_TOP + SCOUT_MENU_ROWS * SCOUT_MENU_ROW_HEIGHT <= 64,
    "the last row stays on the screen");
_Static_assert(
    SCOUT_MENU_ROW_TOP + SCOUT_MENU_ROWS_FOOTER * SCOUT_MENU_ROW_HEIGHT < SCOUT_MENU_FOOTER_LINE,
    "a blank row between the last row and the footer rule");

struct ScoutMenu {
    View* view;
    ScoutMenuCallback callback;
    void* context;
};

typedef struct {
    uint8_t glyph;
    char label[SCOUT_MENU_LABEL_MAX];
    char value[SCOUT_MENU_VALUE_MAX];
} ScoutMenuRow;

typedef struct {
    char title[20];
    char tab[SCOUT_MENU_TAB_MAX];
    char footer[SCOUT_MENU_FOOTER_MAX];
    char empty[SCOUT_MENU_EMPTY_MAX];
    ScoutMenuRow rows[SCOUT_MENU_ROWS_MAX];
    uint8_t count;
    uint8_t selected;
    uint8_t offset;
} ScoutMenuModel;

static uint8_t scout_menu_rows_shown(const ScoutMenuModel* model) {
    return model->footer[0] ? SCOUT_MENU_ROWS_FOOTER : SCOUT_MENU_ROWS;
}

static void scout_menu_scroll_to_selected(ScoutMenuModel* model) {
    const uint8_t shown = scout_menu_rows_shown(model);
    if(model->selected < model->offset) {
        model->offset = model->selected;
    } else if(model->selected >= model->offset + shown) {
        model->offset = model->selected - shown + 1;
    }
}

static void scout_menu_draw(Canvas* canvas, void* data) {
    ScoutMenuModel* model = data;
    canvas_clear(canvas);
    scout_draw_header(canvas, model->title, model->tab);

    const uint8_t shown = scout_menu_rows_shown(model);
    const bool scrollbar = model->count > shown;
    const int32_t row_width = scrollbar ? 123 : 128;
    // Label baseline 3 px above the row's bottom keeps its 2 px descent inside the box
    const int32_t baseline = SCOUT_MENU_ROW_HEIGHT - 3;
    const int32_t glyph_top = (SCOUT_MENU_ROW_HEIGHT - SCOUT_GLYPH_SIZE) / 2;

    if(!model->count) {
        canvas_set_font(canvas, FontSecondary);
        const int32_t middle = model->footer[0] ? 33 : 39;
        elements_multiline_text_aligned(
            canvas, 64, middle, AlignCenter, AlignCenter, model->empty);
    }

    for(uint8_t i = 0; i < shown; i++) {
        const uint8_t index = model->offset + i;
        if(index >= model->count) break;
        const ScoutMenuRow* row = &model->rows[index];
        const int32_t y = SCOUT_MENU_ROW_TOP + i * SCOUT_MENU_ROW_HEIGHT;

        if(index == model->selected) {
            canvas_draw_rbox(canvas, 0, y, row_width, SCOUT_MENU_ROW_HEIGHT, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        scout_draw_glyph(canvas, row->glyph, 3, y + glyph_top);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 16, y + baseline, row->label);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, row_width - 4, y + baseline, AlignRight, AlignBottom, row->value);
        canvas_set_color(canvas, ColorBlack);
    }

    if(scrollbar) {
        elements_scrollbar_pos(
            canvas,
            128,
            SCOUT_MENU_ROW_TOP,
            shown * SCOUT_MENU_ROW_HEIGHT,
            model->selected,
            model->count);
    }

    if(model->footer[0]) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_line(canvas, 0, SCOUT_MENU_FOOTER_LINE, 127, SCOUT_MENU_FOOTER_LINE);
        // Centred; one wider than the screen starts at its left edge: the first word stays whole
        const int32_t width = canvas_string_width(canvas, model->footer);
        canvas_draw_str(canvas, MAX(0, 64 - width / 2), SCOUT_MENU_FOOTER_BASELINE, model->footer);
    }
}

static bool scout_menu_input(InputEvent* event, void* context) {
    ScoutMenu* menu = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    uint32_t fire = UINT32_MAX;
    bool consumed = false;
    with_view_model(
        menu->view,
        ScoutMenuModel * model,
        {
            if(event->key == InputKeyUp && model->count) {
                model->selected = model->selected ? model->selected - 1 : model->count - 1;
                scout_menu_scroll_to_selected(model);
                consumed = true;
            } else if(event->key == InputKeyDown && model->count) {
                model->selected = model->selected + 1 < model->count ? model->selected + 1 : 0;
                scout_menu_scroll_to_selected(model);
                consumed = true;
            } else if(event->type == InputTypeShort) {
                if(event->key == InputKeyOk && model->count) {
                    fire = model->selected;
                } else if(event->key == InputKeyRight && model->tab[0]) {
                    fire = SCOUT_MENU_EVENT_TAB;
                }
            }
        },
        consumed);

    // After the model lock is released: a view model is never held across a callback
    if(fire != UINT32_MAX && menu->callback) {
        menu->callback(menu->context, fire);
        consumed = true;
    }
    return consumed;
}

ScoutMenu* scout_menu_alloc(void) {
    ScoutMenu* menu = malloc(sizeof(ScoutMenu));
    menu->callback = NULL;
    menu->context = NULL;
    menu->view = view_alloc();
    view_allocate_model(menu->view, ViewModelTypeLocking, sizeof(ScoutMenuModel));
    view_set_context(menu->view, menu);
    view_set_draw_callback(menu->view, scout_menu_draw);
    view_set_input_callback(menu->view, scout_menu_input);
    scout_menu_reset(menu, "", NULL);
    return menu;
}

void scout_menu_free(ScoutMenu* menu) {
    furi_check(menu);
    view_free(menu->view);
    free(menu);
}

View* scout_menu_get_view(ScoutMenu* menu) {
    furi_check(menu);
    return menu->view;
}

void scout_menu_set_callback(ScoutMenu* menu, ScoutMenuCallback callback, void* context) {
    furi_check(menu);
    menu->callback = callback;
    menu->context = context;
}

void scout_menu_reset(ScoutMenu* menu, const char* title, const char* tab) {
    furi_check(menu);
    with_view_model(
        menu->view,
        ScoutMenuModel * model,
        {
            memset(model, 0, sizeof(ScoutMenuModel));
            strlcpy(model->title, title, sizeof(model->title));
            if(tab) strlcpy(model->tab, tab, sizeof(model->tab));
        },
        true);
}

void scout_menu_add(ScoutMenu* menu, ScoutGlyph glyph, const char* label, const char* value) {
    furi_check(menu);
    with_view_model(
        menu->view,
        ScoutMenuModel * model,
        {
            if(model->count < SCOUT_MENU_ROWS_MAX) {
                ScoutMenuRow* row = &model->rows[model->count++];
                row->glyph = glyph;
                strlcpy(row->label, label, sizeof(row->label));
                strlcpy(row->value, value, sizeof(row->value));
            }
        },
        true);
}

void scout_menu_set_footer(ScoutMenu* menu, const char* footer) {
    furi_check(menu);
    with_view_model(
        menu->view,
        ScoutMenuModel * model,
        {
            strlcpy(model->footer, footer, sizeof(model->footer));
            // It may cover the selected row
            scout_menu_scroll_to_selected(model);
        },
        true);
}

void scout_menu_set_empty(ScoutMenu* menu, const char* text) {
    furi_check(menu);
    with_view_model(
        menu->view,
        ScoutMenuModel * model,
        { strlcpy(model->empty, text, sizeof(model->empty)); },
        true);
}

void scout_menu_set_selected(ScoutMenu* menu, uint32_t index) {
    furi_check(menu);
    with_view_model(
        menu->view,
        ScoutMenuModel * model,
        {
            if(index < model->count) {
                model->selected = index;
                scout_menu_scroll_to_selected(model);
            }
        },
        true);
}

uint32_t scout_menu_get_selected(ScoutMenu* menu) {
    furi_check(menu);
    uint32_t selected = 0;
    with_view_model(menu->view, ScoutMenuModel * model, { selected = model->selected; }, false);
    return selected;
}
