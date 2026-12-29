#include "../paxton_app.h"
#include <dolphin/dolphin.h>

static void read_stop(PaxtonApp* app) {
    if(!app->reader) return;

    hitag2_reader_stop(app->reader);
    hitag2_reader_free(app->reader);
    app->reader = NULL;
    notification_message(app->notifications, &sequence_blink_stop);
}

static void read_fail(PaxtonApp* app, PaxtonMessage message, bool can_retry) {
    read_stop(app);
    app->screen = (PaxtonScreen){
        .kind = PaxtonScreenMessage,
        .message = message,
        .keys = {.left = "Back", .ok = can_retry ? "Retry" : NULL},
    };
    paxton_view_set(app->view, &app->screen);
    notification_message(app->notifications, &sequence_error);
}

static void read_start(PaxtonApp* app) {
    app->reader = hitag2_reader_alloc();
    if(!app->reader) {
        read_fail(app, PaxtonMessageNoMemory, false);
        return;
    }
    app->screen = (PaxtonScreen){.kind = PaxtonScreenRead};
    paxton_view_set(app->view, &app->screen);
    notification_message(app->notifications, &sequence_blink_start_cyan);
    hitag2_reader_start(app->reader);
}

void paxton_scene_read_on_enter(void* context) {
    PaxtonApp* app = context;
    dolphin_deed(DolphinDeedRfidRead);
    read_start(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, PaxtonAppViewScreen);
}

static void read_tick(PaxtonApp* app) {
    Hitag2Session session;
    hitag2_reader_get_session(app->reader, &session);

    switch(session.state) {
    case Hitag2Reading: {
        const bool changed = session.fob.known != app->screen.fob.known ||
                             session.heard != app->screen.heard;
        app->screen.waited = changed ? 0 : app->screen.waited + 1;
        app->screen.fob = session.fob;
        app->screen.heard = session.heard;
        app->screen.pages = session.pages;
        paxton_view_set(app->view, &app->screen);
        break;
    }
    case Hitag2Done:
        read_stop(app);
        paxton_app_set_fob(app, &session.fob, NULL);
        notification_message(app->notifications, &sequence_success);
        dolphin_deed(DolphinDeedRfidReadSuccess);
        scene_manager_next_scene(app->scene_manager, PaxtonSceneFob);
        break;
    case Hitag2TalksFirst:
        read_fail(app, PaxtonMessageTalksFirst, true);
        break;
    }
}

bool paxton_scene_read_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;

    if(event.type == SceneManagerEventTypeTick) {
        if(app->reader) read_tick(app);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == PaxtonEventLeft) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }
    if(event.event == PaxtonEventOk && !app->reader) {
        read_start(app);
        return true;
    }
    return false;
}

void paxton_scene_read_on_exit(void* context) {
    PaxtonApp* app = context;
    read_stop(app);
}
