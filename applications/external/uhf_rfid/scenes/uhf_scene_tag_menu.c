#include "../uhf_app_i.h"

enum SubmenuIndex {
    SubmenuIndexSave,
    SubmenuIndexInfo,
    SubmenuIndexWrite,
    SubmenuIndexKill,
};

void uhf_scene_tag_menu_submenu_callback(void* ctx, uint32_t index) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, index);
}

void uhf_scene_tag_menu_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;

    Submenu* submenu = uhf_app->submenu;

    submenu_add_item(
        submenu, "Save", SubmenuIndexSave, uhf_scene_tag_menu_submenu_callback, uhf_app);
    submenu_add_item(
        submenu, "Info", SubmenuIndexInfo, uhf_scene_tag_menu_submenu_callback, uhf_app);
    submenu_add_item(
        submenu, "Write to Tag", SubmenuIndexWrite, uhf_scene_tag_menu_submenu_callback, uhf_app);

    uhf_add_tag_menu_items(uhf_app, uhf_scene_tag_menu_submenu_callback);
    // there is nothing to kill if the tag was made up here
    if(scene_manager_has_previous_scene(uhf_app->scene_manager, UHFSceneReadTagSuccess)) {
        submenu_add_item(
            submenu, "Kill Tag", SubmenuIndexKill, uhf_scene_tag_menu_submenu_callback, uhf_app);
    }

    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneTagMenu));

    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewMenu);
}

bool uhf_scene_tag_menu_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;

    // Back is left unconsumed and returns to the read result
    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneTagMenu, event.event);
        if(event.event == SubmenuIndexSave) {
            scene_manager_set_scene_state(
                uhf_app->scene_manager, UHFSceneSaveName, UHFSaveModeTag);
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneSaveName);
            consumed = true;
        } else if(event.event == SubmenuIndexInfo) {
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneDeviceInfo);
            consumed = true;
        } else if(event.event == SubmenuIndexWrite) {
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneWriteTag);
            consumed = true;
        } else if(event.event == SubmenuIndexKill) {
            // start from the password that was read, if there is one
            UHFTag* uhf_tag = uhf_app->uhf_device->uhf_tag_wrapper->uhf_tag;
            const uint8_t* kill_pwd = uhf_tag_get_kill_pwd(uhf_tag);
            memset(uhf_app->editor.used_kill_pwd, 0, UHF_PASSWORD_BYTES);
            if(kill_pwd) memcpy(uhf_app->editor.used_kill_pwd, kill_pwd, UHF_PASSWORD_BYTES);
            scene_manager_set_scene_state(
                uhf_app->scene_manager, UHFSceneKillTag, UHFKillStepAskPassword);
            scene_manager_next_scene(uhf_app->scene_manager, UHFSceneKillTag);
            consumed = true;
        } else {
            consumed = uhf_open_tag_menu_item(uhf_app, event.event);
        }
    }

    return consumed;
}

void uhf_scene_tag_menu_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;

    submenu_reset(uhf_app->submenu);
}
