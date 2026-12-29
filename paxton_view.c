#include "paxton_view.h"

#include <furi.h>

struct PaxtonView {
    View* view;
    ViewDispatcher* view_dispatcher;
};

static void paxton_view_draw_callback(Canvas* canvas, void* model) {
    paxton_draw(canvas, model);
}

// A key the screen does not offer does nothing. Back is left to the scene.
static bool paxton_view_input_callback(InputEvent* event, void* context) {
    PaxtonView* paxton_view = context;

    const bool scroll = event->key == InputKeyUp || event->key == InputKeyDown;
    if(event->type != InputTypeShort && !(scroll && event->type == InputTypeRepeat)) return false;

    uint32_t send = 0;
    with_view_model(
        paxton_view->view,
        PaxtonScreen * screen,
        {
            if(event->key == InputKeyLeft && screen->keys.left) send = PaxtonEventLeft;
            if(event->key == InputKeyOk && screen->keys.ok) send = PaxtonEventOk;
            if(event->key == InputKeyRight && screen->keys.right) send = PaxtonEventRight;
            if(screen->kind == PaxtonScreenMemory) {
                if(event->key == InputKeyUp) send = PaxtonEventUp;
                if(event->key == InputKeyDown) send = PaxtonEventDown;
            }
        },
        false);

    if(!send) return false;
    view_dispatcher_send_custom_event(paxton_view->view_dispatcher, send);
    return true;
}

PaxtonView* paxton_view_alloc(ViewDispatcher* view_dispatcher) {
    PaxtonView* paxton_view = malloc(sizeof(PaxtonView));

    paxton_view->view_dispatcher = view_dispatcher;
    paxton_view->view = view_alloc();
    view_allocate_model(paxton_view->view, ViewModelTypeLocking, sizeof(PaxtonScreen));
    view_set_context(paxton_view->view, paxton_view);
    view_set_draw_callback(paxton_view->view, paxton_view_draw_callback);
    view_set_input_callback(paxton_view->view, paxton_view_input_callback);

    return paxton_view;
}

void paxton_view_free(PaxtonView* paxton_view) {
    view_free(paxton_view->view);
    free(paxton_view);
}

View* paxton_view_get_view(PaxtonView* paxton_view) {
    return paxton_view->view;
}

void paxton_view_set(PaxtonView* paxton_view, const PaxtonScreen* screen) {
    with_view_model(paxton_view->view, PaxtonScreen * model, { *model = *screen; }, true);
}
