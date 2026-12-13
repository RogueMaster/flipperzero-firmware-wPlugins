#include "../nfc_magic_app_i.h"

enum SubmenuIndex {
    SubmenuIndexWrite,
    SubmenuIndexWipe,
    SubmenuIndexDump,
    SubmenuIndexWriteUid,
};

void nfc_magic_scene_gen1_menu_submenu_callback(void* context, uint32_t index) {
    NfcMagicApp* instance = context;

    view_dispatcher_send_custom_event(instance->view_dispatcher, index);
}

void nfc_magic_scene_gen1_menu_on_enter(void* context) {
    NfcMagicApp* instance = context;
    instance->write_uid_mode = false;

    Submenu* submenu = instance->submenu;
    submenu_add_item(
        submenu, "Write", SubmenuIndexWrite, nfc_magic_scene_gen1_menu_submenu_callback, instance);
    if(nfc_magic_app_get_write_uid_len(instance) != 0) {
        submenu_add_item(
            submenu,
            "Write UID",
            SubmenuIndexWriteUid,
            nfc_magic_scene_gen1_menu_submenu_callback,
            instance);
    }
    submenu_add_item(
        submenu, "Wipe", SubmenuIndexWipe, nfc_magic_scene_gen1_menu_submenu_callback, instance);
    submenu_add_item(
        submenu, "Dump", SubmenuIndexDump, nfc_magic_scene_gen1_menu_submenu_callback, instance);

    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneGen1Menu));
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewMenu);
}

bool nfc_magic_scene_gen1_menu_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubmenuIndexWrite) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneFileSelect);
            consumed = true;
        } else if(event.event == SubmenuIndexWipe) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWipe);
            consumed = true;
        } else if(event.event == SubmenuIndexDump) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneDump);
            consumed = true;
        } else if(event.event == SubmenuIndexWriteUid) {
            nfc_magic_app_start_write_uid(instance);
            scene_manager_set_scene_state(instance->scene_manager, NfcMagicSceneWriteUidSource, 0);
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidSource);
            consumed = true;
        }
        scene_manager_set_scene_state(instance->scene_manager, NfcMagicSceneGen1Menu, event.event);
    } else if(event.type == SceneManagerEventTypeBack) {
        consumed = scene_manager_search_and_switch_to_previous_scene(
            instance->scene_manager, NfcMagicSceneStart);
    }

    return consumed;
}

void nfc_magic_scene_gen1_menu_on_exit(void* context) {
    NfcMagicApp* instance = context;

    submenu_reset(instance->submenu);
}
