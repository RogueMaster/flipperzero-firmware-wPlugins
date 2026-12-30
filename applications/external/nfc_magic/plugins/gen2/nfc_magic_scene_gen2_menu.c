#include "../../nfc_magic_app_i.h"

// The menu of a Gen2 card, and of a plain MIFARE Classic one that may turn out to be magic.

enum ItemIndex {
    ItemIndexWrite,
    ItemIndexWriteUid,
    ItemIndexWipe,
};

void nfc_magic_scene_gen2_menu_on_enter(void* context) {
    NfcMagicApp* instance = context;

    MagicModel* model = nfc_magic_app_open_card_menu(instance);
    magic_model_add_item(model, ItemIndexWrite, "Write", NULL);
    if(nfc_magic_app_get_write_uid_len(instance) != 0) {
        magic_model_add_item(model, ItemIndexWriteUid, "Write UID", NULL);
    }
    magic_model_add_item(model, ItemIndexWipe, "Wipe", NULL);
    magic_model_select_item(
        model, scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneGen2Menu));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_gen2_menu_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event <= ItemIndexWipe) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneGen2Menu, event.event);
            instance->gen2_poller_is_wipe_mode = (event.event == ItemIndexWipe);
            consumed = true;
        }
        if(event.event == ItemIndexWrite) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneFileSelect);
        } else if(event.event == ItemIndexWriteUid) {
            nfc_magic_app_enter_write_uid(instance);
        } else if(event.event == ItemIndexWipe) {
            // The keys come first: only they tell how much of the card can be wiped
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneMfClassicDictAttack);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_gen2_menu_on_exit(void* context) {
    UNUSED(context);
}
