#include "panel.h"

#include <furi.h>

#define HOLD_FRAME_MS 50

struct SubGhzPanel {
    View* view;
    FuriTimer* timer;
    SubGhzPanelCallback callback;
    void* context;
    uint8_t pressed; // a bit for each key that went down on this screen
};

static void subghz_panel_draw(Canvas* canvas, void* model) {
    const SubGhzPanelModel* panel = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(panel->draw) panel->draw(canvas, panel);
}

static void subghz_panel_hold(SubGhzPanel* panel, bool down) {
    with_view_model(
        panel->view,
        SubGhzPanelModel * model,
        { ink_hold_set(&model->hold, down, furi_get_tick()); },
        true);
    if(down) {
        furi_timer_start(panel->timer, HOLD_FRAME_MS);
    } else {
        furi_timer_stop(panel->timer);
    }
}

// Draws the bar while it fills
static void subghz_panel_timer(void* context) {
    SubGhzPanel* panel = context;
    with_view_model(panel->view, SubGhzPanelModel * model, { UNUSED(model); }, true);
}

static bool subghz_panel_input(InputEvent* event, void* context) {
    SubGhzPanel* panel = context;
    if(event->key == InputKeyBack) return false;

    // The rest of a press that began on the screen before says nothing here
    const uint8_t key = 1 << event->key;
    if(event->type == InputTypePress) panel->pressed |= key;
    if(!(panel->pressed & key)) return true;
    if(event->type == InputTypeRelease) panel->pressed &= ~key;
    if(event->type == InputTypeLong) return false;

    bool holds = false;
    bool moved = false;
    const bool step = (event->type == InputTypeShort) || (event->type == InputTypeRepeat);
    with_view_model(
        panel->view,
        SubGhzPanelModel * model,
        {
            holds = model->asks_to_hold;
            if(model->rows && step &&
               ((event->key == InputKeyUp) || (event->key == InputKeyDown))) {
                ink_list_move(
                    &model->list, (event->key == InputKeyUp) ? -1 : 1, model->count, model->rows);
                moved = true;
            }
        },
        moved);
    if(moved) return true;

    // Any other key lets go as well
    if(holds && ((event->type == InputTypePress) || (event->type == InputTypeShort) ||
                 (event->type == InputTypeRelease))) {
        subghz_panel_hold(panel, (event->key == InputKeyRight) && (event->type == InputTypePress));
    }
    panel->callback(panel->context, SUBGHZ_PANEL_KEY(event->key, event->type));
    return true;
}

// Also called when the next screen is another one of this view
static void subghz_panel_exit(void* context) {
    SubGhzPanel* panel = context;
    panel->pressed = 0;
    subghz_panel_hold(panel, false);
}

SubGhzPanel* subghz_panel_alloc(SubGhzPanelCallback callback, void* context) {
    SubGhzPanel* panel = malloc(sizeof(SubGhzPanel));
    panel->callback = callback;
    panel->context = context;
    panel->timer = furi_timer_alloc(subghz_panel_timer, FuriTimerTypePeriodic, panel);
    panel->view = view_alloc();
    view_allocate_model(panel->view, ViewModelTypeLocking, sizeof(SubGhzPanelModel));
    view_set_context(panel->view, panel);
    view_set_draw_callback(panel->view, subghz_panel_draw);
    view_set_input_callback(panel->view, subghz_panel_input);
    view_set_exit_callback(panel->view, subghz_panel_exit);
    return panel;
}

void subghz_panel_free(SubGhzPanel* panel) {
    furi_assert(panel);
    furi_timer_free(panel->timer);
    view_free(panel->view);
    free(panel);
}

View* subghz_panel_get_view(SubGhzPanel* panel) {
    furi_assert(panel);
    return panel->view;
}

SubGhzPanelModel* subghz_panel_open(SubGhzPanel* panel, SubGhzPanelDraw draw) {
    SubGhzPanelModel* model = subghz_panel_lock(panel);
    memset(model, 0, sizeof(SubGhzPanelModel));
    model->draw = draw;
    model->heard = SUBGHZ_GEO_NONE;
    return model;
}

SubGhzPanelModel* subghz_panel_lock(SubGhzPanel* panel) {
    furi_assert(panel);
    return view_get_model(panel->view);
}

void subghz_panel_unlock(SubGhzPanel* panel) {
    furi_assert(panel);
    view_commit_model(panel->view, true);
}

uint16_t subghz_panel_get_selected(SubGhzPanel* panel) {
    uint16_t selected;
    with_view_model(
        panel->view, SubGhzPanelModel * model, { selected = model->list.selected; }, false);
    return selected;
}

bool subghz_panel_take_held(SubGhzPanel* panel) {
    furi_assert(panel);
    bool held;
    with_view_model(
        panel->view,
        SubGhzPanelModel * model,
        {
            held = ink_hold_progress(&model->hold, furi_get_tick()) >= 1.0f;
            if(held) ink_hold_set(&model->hold, false, 0);
        },
        held);
    return held;
}
