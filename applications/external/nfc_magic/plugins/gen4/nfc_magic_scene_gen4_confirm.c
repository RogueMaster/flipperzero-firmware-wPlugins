#include "../../nfc_magic_app_i.h"

// The question before a Gen 4 card gets its default settings or a new password. gen4_action says
// which.

void nfc_magic_scene_gen4_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;

    const bool is_reset = (instance->gen4_action == NfcMagicGen4ActionReset);
    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, is_reset ? "Reset?" : "New password?", "Gen 4");
    model->hold_key = InputKeyRight;
    if(is_reset) {
        magic_model_set_message(
            model, InkGlyphUnknown, "Default settings", "The password becomes", "00 00 00 00");
        model->hold_action = "Reset";
    } else {
        magic_model_set_message(
            model, InkGlyphUnknown, NULL, "Write it down: the card", "asks for it from now on");
        nfc_magic_text_uid(
            model->message.head,
            MAGIC_TEXT_SIZE,
            instance->gen4_password_new.bytes,
            GEN4_PASSWORD_LEN);
        model->hold_action = "Set";
    }
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_gen4_confirm_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventHeld) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4Run);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_gen4_confirm_on_exit(void* context) {
    UNUSED(context);
}
