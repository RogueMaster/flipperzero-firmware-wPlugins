#include "../nfc_magic_app_i.h"

// Takes the new UID from a saved card: only its UID, whatever else the file holds, and only when
// its length is the tag's. The UID input comes next, filled in, so the UID can be checked or
// tweaked before the confirm screen.
void nfc_magic_scene_write_uid_file_on_enter(void* context) {
    NfcMagicApp* instance = context;

    instance->source_uid_mismatch = false;

    if(nfc_magic_load_from_file_select(instance)) {
        size_t uid_len = 0;
        const uint8_t* uid = nfc_device_get_uid(instance->source_dev, &uid_len);

        if(uid_len != instance->new_uid_len) {
            instance->source_uid_mismatch = true;
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrongCard);
        } else {
            memcpy(instance->new_uid, uid, uid_len);
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidInput);
        }
    } else {
        scene_manager_previous_scene(instance->scene_manager);
    }
}

bool nfc_magic_scene_write_uid_file_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void nfc_magic_scene_write_uid_file_on_exit(void* context) {
    UNUSED(context);
}
