#include "../nfc_magic_app_i.h"

enum ItemIndex {
    ItemIndexUnlock,
    ItemIndexReset,
};

void nfc_magic_scene_gen4_actions_menu_on_enter(void* context) {
    NfcMagicApp* instance = context;

    MagicModel* model =
        nfc_magic_app_open_screen(instance, MagicScreenList, "Gen 4 actions", NULL);
    magic_model_add_item(model, ItemIndexUnlock, "Unlock with password", NULL);
    magic_model_add_item(model, ItemIndexReset, "Reset the card", NULL);
    magic_model_select_item(
        model,
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneGen4ActionsMenu));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_gen4_actions_menu_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == ItemIndexUnlock || event.event == ItemIndexReset) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneGen4ActionsMenu, event.event);
            // These come without a scan, so it may still be the last scanned card's
            instance->protocol = NfcMagicProtocolGen4;
            consumed = true;
        }
        if(event.event == ItemIndexUnlock) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneKeyInput);
        } else if(event.event == ItemIndexReset) {
            instance->gen4_action = NfcMagicGen4ActionReset;
            if(nfc_magic_app_load_plugin(instance, NfcMagicPluginIdGen4)) {
                scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4Confirm);
            }
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_gen4_actions_menu_on_exit(void* context) {
    UNUSED(context);
}
