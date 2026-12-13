#include "../nfc_magic_app_i.h"

enum SubmenuIndex {
    SubmenuIndexManual,
    SubmenuIndexSavedCard,
};

static void nfc_magic_scene_write_uid_source_submenu_callback(void* context, uint32_t index) {
    NfcMagicApp* instance = context;

    view_dispatcher_send_custom_event(instance->view_dispatcher, index);
}

void nfc_magic_scene_write_uid_source_on_enter(void* context) {
    NfcMagicApp* instance = context;

    Submenu* submenu = instance->submenu;
    submenu_set_header(submenu, "New UID from");
    submenu_add_item(
        submenu,
        "Enter Manually",
        SubmenuIndexManual,
        nfc_magic_scene_write_uid_source_submenu_callback,
        instance);
    submenu_add_item(
        submenu,
        "Saved Card",
        SubmenuIndexSavedCard,
        nfc_magic_scene_write_uid_source_submenu_callback,
        instance);

    submenu_set_selected_item(
        submenu,
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneWriteUidSource));
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewMenu);
}

bool nfc_magic_scene_write_uid_source_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubmenuIndexManual) {
            // Start from the tag's own UID again, not from a saved card picked before Back.
            nfc_magic_app_start_write_uid(instance);
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidInput);
            consumed = true;
        } else if(event.event == SubmenuIndexSavedCard) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidFile);
            consumed = true;
        }
        scene_manager_set_scene_state(
            instance->scene_manager, NfcMagicSceneWriteUidSource, event.event);
    }

    return consumed;
}

void nfc_magic_scene_write_uid_source_on_exit(void* context) {
    NfcMagicApp* instance = context;

    submenu_reset(instance->submenu);
}
