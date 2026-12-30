#include "../../nfc_magic_app_i.h"

enum ItemIndex {
    ItemIndexWrite, // clone a saved .nfc onto the card (like the other magic types)
    ItemIndexWriteUid, // enter a UID by hand
    ItemIndexWipe, // zero every data block
    ItemIndexInfo, // read + show the card in front of you
};

// Nothing writes a gen3 card yet, so this takes the place of its menu. Info only reads.
static void nfc_magic_scene_iso15693_show_gen3(NfcMagicApp* app) {
    MagicModel* model = nfc_magic_app_open_screen(app, MagicScreenMessage, "NfcV Gen 3", NULL);
    magic_model_set_message(
        model, InkGlyphLock, "In development", "This app can't write", "Gen 3 cards yet");
    model->left = "Back";
    model->right = "Info";
    nfc_magic_app_show_screen(app);
}

void nfc_magic_scene_iso15693_on_enter(void* context) {
    NfcMagicApp* app = context;

    if(app->iso15693_card.type == Iso15693CardTypeGen3) {
        nfc_magic_scene_iso15693_show_gen3(app);
        return;
    }

    MagicModel* model = nfc_magic_app_open_card_menu(app);
    magic_model_add_item(model, ItemIndexWrite, "Write", NULL);
    magic_model_add_item(model, ItemIndexWriteUid, "Write UID", NULL);
    magic_model_add_item(model, ItemIndexWipe, "Wipe", NULL);
    magic_model_add_item(model, ItemIndexInfo, "Info", NULL);
    magic_model_select_item(
        model, scene_manager_get_scene_state(app->scene_manager, NfcMagicSceneIso15693));
    nfc_magic_app_show_screen(app);
}

bool nfc_magic_scene_iso15693_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event <= ItemIndexInfo) {
            scene_manager_set_scene_state(app->scene_manager, NfcMagicSceneIso15693, event.event);
            consumed = true;
        }
        if(event.event == ItemIndexWrite) {
            // Clone a saved ISO15693 .nfc onto the magic card. The file select goes on to Iso15693Write.
            app->iso15693_mode = NfcMagicIso15693ModeClone;
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneFileSelect);
        } else if(event.event == ItemIndexWriteUid) {
            app->iso15693_mode = NfcMagicIso15693ModeWriteUid;
            // The editor starts from the card's own
            memcpy(app->iso15693_target_uid, app->card_uid, ISO15693_3_UID_SIZE);
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneIso15693WriteInput);
        } else if(event.event == ItemIndexWipe) {
            app->iso15693_mode = NfcMagicIso15693ModeWipe;
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneWipeConfirm);
        } else if(event.event == ItemIndexInfo || event.event == MagicViewEventRight) {
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneIso15693GetInfo);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(app);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_iso15693_on_exit(void* context) {
    UNUSED(context);
}
