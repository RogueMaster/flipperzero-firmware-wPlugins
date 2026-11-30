#include "../flipperlog.h"

static void flipperlog_scene_menu_on_select(void* context, uint32_t index) {
    FlipperLogApp* app = context;

    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void flipperlog_scene_menu_on_enter(void* context) {
    FlipperLogApp* app = context;

    submenu_add_item(
        app->submenu, "Save log", FlipperLogEventSaveLog, flipperlog_scene_menu_on_select, app);
    submenu_add_item(
        app->submenu, "Clear log", FlipperLogEventClearLog, flipperlog_scene_menu_on_select, app);
    submenu_add_item(
        app->submenu,
        "Settings",
        FlipperLogEventOpenSettings,
        flipperlog_scene_menu_on_select,
        app);
    submenu_add_item(
        app->submenu, "Help", FlipperLogEventOpenHelp, flipperlog_scene_menu_on_select, app);

    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, FlipperLogSceneMenu));
    view_dispatcher_switch_to_view(app->view_dispatcher, FlipperLogViewIdMenu);
}

bool flipperlog_scene_menu_on_event(void* context, SceneManagerEvent event) {
    FlipperLogApp* app = context;

    if(event.type != SceneManagerEventTypeCustom) {
        return false;
    }

    scene_manager_set_scene_state(app->scene_manager, FlipperLogSceneMenu, event.event);

    switch(event.event) {
    case FlipperLogEventSaveLog:
        scene_manager_next_scene(app->scene_manager, FlipperLogSceneSave);
        return true;
    case FlipperLogEventClearLog:
        flipperlog_app_clear_log(app);
        scene_manager_previous_scene(app->scene_manager);
        return true;
    case FlipperLogEventOpenSettings:
        scene_manager_next_scene(app->scene_manager, FlipperLogSceneSettings);
        return true;
    case FlipperLogEventOpenHelp:
        scene_manager_next_scene(app->scene_manager, FlipperLogSceneHelp);
        return true;
    default:
        return false;
    }
}

void flipperlog_scene_menu_on_exit(void* context) {
    FlipperLogApp* app = context;

    submenu_reset(app->submenu);
}
