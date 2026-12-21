#include "lbj_view_main.h"

#include <furi.h>

struct LbjViewMain {
    View* view;
    LbjViewMainCallback callback;
    void* context;
};

static void lbj_view_main_draw(Canvas* canvas, void* model) {
    lbj_draw_main(canvas, model);
}

/* Keep the selected row on screen */
static void lbj_view_main_scroll(LbjMainModel* model) {
    if(model->count == 0) {
        model->selected = 0;
        model->top = 0;
        return;
    }
    if(model->selected >= model->count) model->selected = model->count - 1;
    if(model->selected < model->top) model->top = model->selected;
    if(model->selected >= model->top + LBJ_MAIN_ROWS) {
        model->top = model->selected - LBJ_MAIN_ROWS + 1;
    }
    if(model->count <= LBJ_MAIN_ROWS) {
        model->top = 0;
    } else if(model->top > model->count - LBJ_MAIN_ROWS) {
        model->top = model->count - LBJ_MAIN_ROWS;
    }
}

static bool lbj_view_main_input(InputEvent* event, void* context) {
    LbjViewMain* instance = context;
    bool consumed = false;

    if((event->type == InputTypeShort || event->type == InputTypeRepeat) &&
       (event->key == InputKeyUp || event->key == InputKeyDown)) {
        with_view_model(
            instance->view,
            LbjMainModel * model,
            {
                if(event->key == InputKeyUp) {
                    if(model->selected > 0) model->selected--;
                } else {
                    if(model->selected + 1 < model->count) model->selected++;
                }
                lbj_view_main_scroll(model);
            },
            true);
        consumed = true;
    } else if(event->type == InputTypeShort && event->key == InputKeyOk) {
        if(instance->callback) instance->callback(LbjViewMainEventOpen, instance->context);
        consumed = true;
    } else if(event->type == InputTypeShort && event->key == InputKeyLeft) {
        if(instance->callback) instance->callback(LbjViewMainEventSettings, instance->context);
        consumed = true;
    }

    return consumed;
}

LbjViewMain* lbj_view_main_alloc(void) {
    LbjViewMain* instance = malloc(sizeof(LbjViewMain));
    instance->callback = NULL;
    instance->context = NULL;

    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(LbjMainModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, lbj_view_main_draw);
    view_set_input_callback(instance->view, lbj_view_main_input);

    with_view_model(
        instance->view, LbjMainModel * model, { memset(model, 0, sizeof(*model)); }, false);

    return instance;
}

void lbj_view_main_free(LbjViewMain* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* lbj_view_main_get_view(LbjViewMain* instance) {
    furi_check(instance);
    return instance->view;
}

void lbj_view_main_set_callback(LbjViewMain* instance, LbjViewMainCallback callback, void* context) {
    furi_check(instance);
    instance->callback = callback;
    instance->context = context;
}

void lbj_view_main_update(LbjViewMain* instance, const LbjStore* store, const LbjStatus* status) {
    furi_check(instance);

    with_view_model(
        instance->view,
        LbjMainModel * model,
        {
            /* A selection on the top row follows the newest train; further down
             * it stays with the train it is on while new ones come in above */
            uint32_t selected_id = 0;
            if(model->selected > 0 && model->selected < model->count) {
                selected_id = model->trains[model->selected].id;
            }

            memcpy(model->trains, store->trains, sizeof(model->trains));
            model->count = store->count;
            model->status = *status;

            if(selected_id) {
                int index = lbj_store_find(store, selected_id);
                if(index >= 0) model->selected = (uint8_t)index;
            }
            lbj_view_main_scroll(model);
        },
        true);
}

uint32_t lbj_view_main_get_selected(LbjViewMain* instance) {
    furi_check(instance);
    uint32_t id = 0;

    with_view_model(
        instance->view,
        LbjMainModel * model,
        {
            if(model->selected < model->count) id = model->trains[model->selected].id;
        },
        false);

    return id;
}
