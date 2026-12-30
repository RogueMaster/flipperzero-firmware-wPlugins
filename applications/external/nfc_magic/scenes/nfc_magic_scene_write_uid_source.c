#include "../nfc_magic_app_i.h"

enum ItemIndex {
    ItemIndexManual,
    ItemIndexSavedCard,
};

void nfc_magic_scene_write_uid_source_on_enter(void* context) {
    NfcMagicApp* instance = context;

    MagicModel* model = nfc_magic_app_open_screen(
        instance,
        MagicScreenList,
        "New UID from",
        (instance->new_uid_len == 4) ? "4 bytes" : "7 bytes");
    magic_model_add_item(model, ItemIndexManual, "Enter by hand", NULL);
    magic_model_add_item(model, ItemIndexSavedCard, "Saved card", NULL);
    magic_model_select_item(
        model,
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneWriteUidSource));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_write_uid_source_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == ItemIndexManual || event.event == ItemIndexSavedCard) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneWriteUidSource, event.event);
            consumed = true;
        }
        if(event.event == ItemIndexManual) {
            // Start from the tag's own UID again, not from a saved card picked before Back.
            nfc_magic_app_start_write_uid(instance);
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidInput);
        } else if(event.event == ItemIndexSavedCard) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidFile);
        }
    }

    return consumed;
}

void nfc_magic_scene_write_uid_source_on_exit(void* context) {
    UNUSED(context);
}
