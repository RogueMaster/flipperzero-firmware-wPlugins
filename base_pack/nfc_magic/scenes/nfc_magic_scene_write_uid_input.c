#include "../nfc_magic_app_i.h"

static void nfc_magic_scene_write_uid_input_byte_input_callback(void* context) {
    NfcMagicApp* instance = context;

    view_dispatcher_send_custom_event(
        instance->view_dispatcher, NfcMagicAppCustomEventByteInputDone);
}

void nfc_magic_scene_write_uid_input_on_enter(void* context) {
    NfcMagicApp* instance = context;

    // new_uid is filled in before this screen (the tag's UID, or a saved card's), not here, so
    // coming back from the confirm screen keeps the bytes as the user left them. Its length is the
    // tag's own, so it can't be changed here.
    ByteInput* byte_input = instance->byte_input;
    byte_input_set_header_text(
        byte_input, (instance->new_uid_len == 4) ? "New 4-byte UID" : "New 7-byte UID");
    byte_input_set_result_callback(
        byte_input,
        nfc_magic_scene_write_uid_input_byte_input_callback,
        NULL,
        instance,
        instance->new_uid,
        instance->new_uid_len);
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewByteInput);
}

bool nfc_magic_scene_write_uid_input_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicAppCustomEventByteInputDone) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteUidConfirm);
            consumed = true;
        }
    }
    return consumed;
}

void nfc_magic_scene_write_uid_input_on_exit(void* context) {
    NfcMagicApp* instance = context;

    byte_input_set_result_callback(instance->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(instance->byte_input, "");
}
