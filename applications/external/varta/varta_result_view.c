#include "varta_result_view.h"

#include <furi.h>

struct VartaResultView {
    View* view;
    ViewDispatcher* view_dispatcher;
};

static void varta_result_view_draw_callback(Canvas* canvas, void* model) {
    varta_result_draw(canvas, model);
}

// Back is not handled here, so the view dispatcher passes it on to the scene.
static bool varta_result_view_input_callback(InputEvent* event, void* context) {
    VartaResultView* result_view = context;

    if(event->type != InputTypeShort) return false;

    VartaResultKey key = {0};

    with_view_model(
        result_view->view,
        VartaResult * result,
        {
            if(event->key == InputKeyLeft) key = result->left;
            if(event->key == InputKeyOk) key = result->ok;
            if(event->key == InputKeyRight) key = result->right;
        },
        false);

    if(!key.label) return false;

    view_dispatcher_send_custom_event(result_view->view_dispatcher, key.event);
    return true;
}

VartaResultView* varta_result_view_alloc(ViewDispatcher* view_dispatcher) {
    VartaResultView* result_view = malloc(sizeof(VartaResultView));

    result_view->view_dispatcher = view_dispatcher;
    result_view->view = view_alloc();
    view_allocate_model(result_view->view, ViewModelTypeLocking, sizeof(VartaResult));
    view_set_context(result_view->view, result_view);
    view_set_draw_callback(result_view->view, varta_result_view_draw_callback);
    view_set_input_callback(result_view->view, varta_result_view_input_callback);

    return result_view;
}

void varta_result_view_free(VartaResultView* result_view) {
    view_free(result_view->view);
    free(result_view);
}

View* varta_result_view_get_view(VartaResultView* result_view) {
    return result_view->view;
}

void varta_result_view_set(VartaResultView* result_view, const VartaResult* result) {
    with_view_model(result_view->view, VartaResult * model, { *model = *result; }, true);
}
