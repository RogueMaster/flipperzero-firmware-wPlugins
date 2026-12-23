#include "../trident_i.h"

typedef enum {
    ToolsRecon,
    ToolsFoxhunt,
    ToolsPingscan,
    ToolsMactrack,
    ToolsCsimotion,
    ToolsJoin,
} ToolsIndex;

static void trident_scene_tools_cb(void* context, uint32_t index) {
    TridentApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void trident_scene_tools_on_enter(void* context) {
    TridentApp* app = context;
    Submenu* menu = app->submenu;

    submenu_reset(menu);
    submenu_set_header(menu, "Tools");
    submenu_add_item(menu, "Recon", ToolsRecon, trident_scene_tools_cb, app);
    submenu_add_item(menu, "Fox Hunt", ToolsFoxhunt, trident_scene_tools_cb, app);
    submenu_add_item(menu, "Ping Scan", ToolsPingscan, trident_scene_tools_cb, app);
    submenu_add_item(menu, "MAC Tracker", ToolsMactrack, trident_scene_tools_cb, app);
    submenu_add_item(menu, "CSI Motion Detect", ToolsCsimotion, trident_scene_tools_cb, app);
    submenu_add_item(menu, "Join Network", ToolsJoin, trident_scene_tools_cb, app);

    submenu_set_selected_item(
        menu, scene_manager_get_scene_state(app->scene_manager, TridentSceneTools));

    view_dispatcher_switch_to_view(app->view_dispatcher, TridentViewSubmenu);
}

bool trident_scene_tools_on_event(void* context, SceneManagerEvent event) {
    TridentApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(app->scene_manager, TridentSceneTools, event.event);
        consumed = true;
        switch(event.event) {
        case ToolsRecon:
            trident_launch(app, "Recon", MARAUDER_CMD_RECON, false);
            break;
        case ToolsFoxhunt:
            trident_launch(app, "Fox Hunt", MARAUDER_CMD_FOXHUNT, false);
            break;
        case ToolsPingscan:
            trident_launch(app, "Ping Scan", MARAUDER_CMD_PINGSCAN, false);
            break;
        case ToolsMactrack:
            trident_launch(app, "MAC Tracker", MARAUDER_CMD_MACTRACK, false);
            break;
        case ToolsCsimotion:
            trident_launch(app, "CSI Motion", MARAUDER_CMD_CSIMOTION, false);
            break;
        case ToolsJoin:
            trident_prompt(app, "SSID password (e.g. MyNet pass)", MARAUDER_PFX_JOIN, "Join", "");
            break;
        default:
            consumed = false;
            break;
        }
    }
    return consumed;
}

void trident_scene_tools_on_exit(void* context) {
    TridentApp* app = context;
    submenu_reset(app->submenu);
}
