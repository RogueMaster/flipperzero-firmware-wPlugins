#include "../../nfc_magic_app_i.h"

void nfc_magic_scene_uscuid_ul_pwd_warn_on_enter(void* context) {
    NfcMagicApp* instance = context;

    notification_message(instance->notifications, &sequence_blink_start_yellow);

    MagicModel* model =
        nfc_magic_app_open_screen(instance, MagicScreenMessage, "Use this password?", NULL);
    magic_model_set_message(model, InkGlyphUnknown, NULL, "A wrong one can", "lock the card");
    nfc_magic_text_uid(
        model->message.head, MAGIC_TEXT_SIZE, instance->byte_input_store, USCUID_UL_PWD_SIZE);
    model->hold_key = InputKeyRight;
    model->hold_action = "Use";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_uscuid_ul_pwd_warn_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    // Back returns to the editor to fix the password, Cancel discards it.
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MagicViewEventHeld) {
            // Arm auth: commit the captured password.
            memcpy(instance->uscuid_ul_password, instance->byte_input_store, USCUID_UL_PWD_SIZE);
            instance->uscuid_ul_password_set = true;
        }
        if(event.event == MagicViewEventHeld || event.event == MagicViewEventLeft) {
            nfc_magic_app_switch_to_card_menu(instance);
            consumed = true;
        }
    }
    return consumed;
}

void nfc_magic_scene_uscuid_ul_pwd_warn_on_exit(void* context) {
    NfcMagicApp* instance = context;
    notification_message(instance->notifications, &sequence_blink_stop);
}
