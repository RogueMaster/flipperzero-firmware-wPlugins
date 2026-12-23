#include "sniffer_card_result_view.h"

#include <furi.h>

struct SnifferCardResultView {
    View* view;
    ViewDispatcher* view_dispatcher;
};

static void sniffer_card_result_view_draw_callback(Canvas* canvas, void* model) {
    sniffer_card_result_draw(canvas, model);
}

// Back is not handled here, so the view dispatcher passes it on to the scene.
static bool sniffer_card_result_view_input_callback(InputEvent* event, void* context) {
    SnifferCardResultView* result_view = context;

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        bool moved = false;

        with_view_model(
            result_view->view,
            SnifferCardResult * result,
            { moved = sniffer_card_result_scroll(result, event->key == InputKeyUp ? -1 : 1); },
            moved);

        return true;
    }

    // Held keys scroll the list, and do nothing else twice.
    if(event->type != InputTypeShort) return false;

    SnifferCardResultKey key = {0};

    with_view_model(
        result_view->view,
        SnifferCardResult * result,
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

SnifferCardResultView* sniffer_card_result_view_alloc(ViewDispatcher* view_dispatcher) {
    SnifferCardResultView* result_view = malloc(sizeof(SnifferCardResultView));

    result_view->view_dispatcher = view_dispatcher;
    result_view->view = view_alloc();
    view_allocate_model(result_view->view, ViewModelTypeLocking, sizeof(SnifferCardResult));
    view_set_context(result_view->view, result_view);
    view_set_draw_callback(result_view->view, sniffer_card_result_view_draw_callback);
    view_set_input_callback(result_view->view, sniffer_card_result_view_input_callback);

    return result_view;
}

void sniffer_card_result_view_free(SnifferCardResultView* result_view) {
    view_free(result_view->view);
    free(result_view);
}

View* sniffer_card_result_view_get_view(SnifferCardResultView* result_view) {
    return result_view->view;
}

void sniffer_card_result_view_set(
    SnifferCardResultView* result_view,
    const SnifferCardResult* result) {
    with_view_model(result_view->view, SnifferCardResult * model, { *model = *result; }, true);
}
