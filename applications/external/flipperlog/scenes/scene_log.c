#include "../flipperlog.h"

static void flipperlog_scene_log_on_menu(void* context) {
    FlipperLogApp* app = context;

    view_dispatcher_send_custom_event(app->view_dispatcher, FlipperLogEventOpenMenu);
}

void flipperlog_scene_log_on_enter(void* context) {
    FlipperLogApp* app = context;

    flipperlog_view_log_set_menu_callback(app->view_log, flipperlog_scene_log_on_menu, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FlipperLogViewIdLog);
}

bool flipperlog_scene_log_on_event(void* context, SceneManagerEvent event) {
    FlipperLogApp* app = context;

    if(event.type == SceneManagerEventTypeCustom && event.event == FlipperLogEventOpenMenu) {
        scene_manager_next_scene(app->scene_manager, FlipperLogSceneMenu);
        return true;
    }

    // ? a device that went offline sends nothing, so the screen has to redraw on its own to say so
    if(event.type == SceneManagerEventTypeTick) {
        flipperlog_view_log_refresh(app->view_log);
        return true;
    }

    return false;
}

void flipperlog_scene_log_on_exit(void* context) {
    UNUSED(context);
}
