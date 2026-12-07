#include "../value_block_editor_i.h"

typedef enum {
    VbeMainIndexReadCard,
    VbeMainIndexOpenDump,
    VbeMainIndexLayouts,
    VbeMainIndexSettings,
    VbeMainIndexAbout,
} VbeMainIndex;

static void vbe_scene_main_submenu_callback(void* context, uint32_t index) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void vbe_scene_main_on_enter(void* context) {
    VbeApp* app = context;

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Value Block Editor");
    submenu_add_item(
        app->submenu, "Read card", VbeMainIndexReadCard, vbe_scene_main_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Open dump", VbeMainIndexOpenDump, vbe_scene_main_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Layouts", VbeMainIndexLayouts, vbe_scene_main_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Settings", VbeMainIndexSettings, vbe_scene_main_submenu_callback, app);
    submenu_add_item(
        app->submenu, "About", VbeMainIndexAbout, vbe_scene_main_submenu_callback, app);

    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, VbeSceneMain));

    vbe_switch_view(app, VbeViewSubmenu);
}

bool vbe_scene_main_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(app->scene_manager, VbeSceneMain, event.event);
        consumed = true;
        switch(event.event) {
        case VbeMainIndexReadCard:
            scene_manager_next_scene(app->scene_manager, VbeSceneReadMenu);
            break;
        case VbeMainIndexOpenDump:
            scene_manager_next_scene(app->scene_manager, VbeSceneFileSelect);
            break;
        case VbeMainIndexLayouts:
            app->standalone = true;
            scene_manager_next_scene(app->scene_manager, VbeSceneAdvanced);
            break;
        case VbeMainIndexSettings:
            scene_manager_next_scene(app->scene_manager, VbeSceneSettings);
            break;
        case VbeMainIndexAbout:
            scene_manager_next_scene(app->scene_manager, VbeSceneAbout);
            break;
        default:
            consumed = false;
            break;
        }
    }

    return consumed;
}

void vbe_scene_main_on_exit(void* context) {
    VbeApp* app = context;
    submenu_reset(app->submenu);
}
