#include "lbj_view_detail.h"

#include <furi.h>

struct LbjViewDetail {
    View* view;
    LbjViewDetailCallback callback;
    void* context;
};

static void lbj_view_detail_draw(Canvas* canvas, void* model) {
    lbj_draw_detail(canvas, model);
}

static bool lbj_view_detail_input(InputEvent* event, void* context) {
    LbjViewDetail* instance = context;

    if((event->type == InputTypeShort || event->type == InputTypeRepeat) &&
       (event->key == InputKeyUp || event->key == InputKeyDown)) {
        if(instance->callback) {
            instance->callback(
                (event->key == InputKeyUp) ? LbjViewDetailEventNewer : LbjViewDetailEventOlder,
                instance->context);
        }
        return true;
    }

    return false;
}

LbjViewDetail* lbj_view_detail_alloc(void) {
    LbjViewDetail* instance = malloc(sizeof(LbjViewDetail));
    instance->callback = NULL;
    instance->context = NULL;

    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(LbjDetailModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, lbj_view_detail_draw);
    view_set_input_callback(instance->view, lbj_view_detail_input);

    with_view_model(
        instance->view, LbjDetailModel * model, { memset(model, 0, sizeof(*model)); }, false);

    return instance;
}

void lbj_view_detail_free(LbjViewDetail* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* lbj_view_detail_get_view(LbjViewDetail* instance) {
    furi_check(instance);
    return instance->view;
}

void lbj_view_detail_set_callback(
    LbjViewDetail* instance,
    LbjViewDetailCallback callback,
    void* context) {
    furi_check(instance);
    instance->callback = callback;
    instance->context = context;
}

void lbj_view_detail_update(LbjViewDetail* instance, const LbjDetailModel* data) {
    furi_check(instance);
    with_view_model(instance->view, LbjDetailModel * model, { *model = *data; }, true);
}
