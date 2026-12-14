#include "../ir_school_i.h"

/* A new press resets the card; a repeat or refresh of the press on screen only
 * updates it, so the reader keeps their layer and scroll position. */
static bool show_latest(IrSchoolApp* app, bool is_fresh_card) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    const bool is_new_press = is_fresh_card || app->latest_press != app->card_press;
    if(is_new_press) {
        app->card_press = app->latest_press;
        irs_card_view_set_capture(
            app->card_view, &app->latest, app->has_marked ? &app->marked : NULL);
    } else {
        irs_card_view_update_capture(app->card_view, &app->latest);
    }
    furi_mutex_release(app->latest_mutex);
    return is_new_press;
}

void irs_scene_card_on_enter(void* context) {
    IrSchoolApp* app = context;
    /* Whatever the card showed before is stale: always start from the latest. */
    show_latest(app, true);
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdCard);
}

bool irs_scene_card_on_event(void* context, SceneManagerEvent event) {
    IrSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case IrsEventCaptured:
        if(!show_latest(app, false)) return true;
        app->is_latest_heard = irs_rx_is_running(app->rx);
        ir_school_notify(app, IrsNoticeHeard);
        return true;
    case IrsEventToggleMark:
        app->has_marked = irs_card_view_toggle_mark(app->card_view, &app->marked);
        return true;
    default:
        return false;
    }
}

void irs_scene_card_on_exit(void* context) {
    UNUSED(context);
}
