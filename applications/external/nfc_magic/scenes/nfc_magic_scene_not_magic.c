#include "../nfc_magic_app_i.h"

void nfc_magic_scene_not_magic_on_enter(void* context) {
    NfcMagicApp* instance = context;

    notification_message(instance->notifications, &sequence_error);

    MagicModel* model =
        nfc_magic_app_open_screen(instance, MagicScreenMessage, "Check card", NULL);
    magic_model_set_message(
        model, InkGlyphCross, "Not a magic card", "Works with Gen 1, 2, 4,", "USCUID-UL and NfcV");
    model->left = "Back";
    model->ok = "Again";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_not_magic_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MagicViewEventOk) {
            consumed = scene_manager_previous_scene(instance->scene_manager);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_not_magic_on_exit(void* context) {
    UNUSED(context);
}
