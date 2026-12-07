#include "../value_block_editor_i.h"

#include <stdio.h>

enum {
    ItemSetValue,
    ItemReset,
    ItemUndo,
    ItemBlockInfo,
};

static void vbe_scene_value_menu_callback(void* context, uint32_t id) {
    VbeApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventListItem + id);
}

void vbe_scene_value_menu_on_enter(void* context) {
    VbeApp* app = context;

    char title[16];
    snprintf(title, sizeof(title), "S%d B%d", app->edit_block >> 2, app->edit_block & 3);
    vbe_list_reset(app->list, title);
    vbe_list_add(app->list, "Set value", "", ItemSetValue);
    vbe_list_add(app->list, "Reset to 0", "", ItemReset);
    vbe_list_add(app->list, "Undo changes", "", ItemUndo);
    vbe_list_add(app->list, "Block info", "", ItemBlockInfo);
    vbe_list_set_callback(app->list, vbe_scene_value_menu_callback, app);
    vbe_list_set_selected(
        app->list, scene_manager_get_scene_state(app->scene_manager, VbeSceneValueMenu));

    vbe_switch_view(app, VbeViewList);
}

bool vbe_scene_value_menu_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event >= VbeCustomEventListItem) {
        const uint32_t id = event.event - VbeCustomEventListItem;
        scene_manager_set_scene_state(app->scene_manager, VbeSceneValueMenu, id);
        consumed = true;

        switch(id) {
        case ItemSetValue:
            scene_manager_next_scene(app->scene_manager, VbeSceneSetValue);
            break;
        case ItemReset:
            vbe_session_value_set(app->session, app->edit_block, 0);
            app->pending_toast = "Set to 0";
            scene_manager_previous_scene(app->scene_manager);
            break;
        case ItemUndo:
            vbe_session_revert_block(app->session, app->edit_block);
            app->pending_toast = "Back to card value";
            scene_manager_previous_scene(app->scene_manager);
            break;
        case ItemBlockInfo:
            scene_manager_next_scene(app->scene_manager, VbeSceneBlockInfo);
            break;
        default:
            consumed = false;
            break;
        }
    }
    return consumed;
}

void vbe_scene_value_menu_on_exit(void* context) {
    UNUSED(context);
}
