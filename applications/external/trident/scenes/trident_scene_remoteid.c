#include "../trident_i.h"

typedef enum {
    RemoteidScan,
    RemoteidList,
    RemoteidClear,
} RemoteidIndex;

static void trident_scene_remoteid_cb(void* context, uint32_t index) {
    TridentApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void trident_scene_remoteid_on_enter(void* context) {
    TridentApp* app = context;
    Submenu* menu = app->submenu;

    submenu_reset(menu);
    submenu_set_header(menu, "Drone Remote ID");
    submenu_add_item(menu, "Scan for Drones", RemoteidScan, trident_scene_remoteid_cb, app);
    submenu_add_item(menu, "List Detected", RemoteidList, trident_scene_remoteid_cb, app);
    submenu_add_item(menu, "Clear List", RemoteidClear, trident_scene_remoteid_cb, app);

    submenu_set_selected_item(
        menu, scene_manager_get_scene_state(app->scene_manager, TridentSceneRemoteid));

    view_dispatcher_switch_to_view(app->view_dispatcher, TridentViewSubmenu);
}

bool trident_scene_remoteid_on_event(void* context, SceneManagerEvent event) {
    TridentApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(app->scene_manager, TridentSceneRemoteid, event.event);
        consumed = true;
        switch(event.event) {
        case RemoteidScan:
            trident_launch(app, "Remote ID Scan", MARAUDER_CMD_REMOTEID_SCAN, false);
            break;
        case RemoteidList:
            trident_launch(app, "Drones Found", MARAUDER_CMD_REMOTEID_LIST, false);
            break;
        case RemoteidClear:
            trident_launch(app, "Clear Drones", MARAUDER_CMD_REMOTEID_CLEAR, false);
            break;
        default:
            consumed = false;
            break;
        }
    }
    return consumed;
}

void trident_scene_remoteid_on_exit(void* context) {
    TridentApp* app = context;
    submenu_reset(app->submenu);
}
