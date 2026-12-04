#include "../signal_school_i.h"

static void show_latest(SignalSchoolApp* app) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    ss_card_view_set_capture(app->card_view, &app->latest, app->has_marked ? &app->marked : NULL);
    furi_mutex_release(app->latest_mutex);
}

void ss_scene_card_on_enter(void* context) {
    SignalSchoolApp* app = context;
    show_latest(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdCard);
}

bool ss_scene_card_on_event(void* context, SceneManagerEvent event) {
    SignalSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case SsEventCaptured:
        show_latest(app);
        signal_school_notify(app, SsNoticeHeard);
        return true;
    case SsEventToggleMark:
        app->has_marked = ss_card_view_toggle_mark(app->card_view, &app->marked);
        return true;
    default:
        return false;
    }
}

void ss_scene_card_on_exit(void* context) {
    UNUSED(context);
}
