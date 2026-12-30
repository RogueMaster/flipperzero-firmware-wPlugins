#include "../nfc_magic_app_i.h"

// A file that can't go onto this card. The scene state is a NfcMagicWrongFile.

void nfc_magic_scene_wrong_card_on_enter(void* context) {
    NfcMagicApp* instance = context;

    notification_message(instance->notifications, &sequence_error);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, "Wrong file", nfc_magic_app_get_card_name(instance));
    switch((NfcMagicWrongFile)scene_manager_get_scene_state(
        instance->scene_manager, NfcMagicSceneWrongCard)) {
    case NfcMagicWrongFileType:
        // The card's own type is at the top
        magic_model_set_message(
            model,
            InkGlyphCross,
            "Wrong type",
            nfc_device_get_name(instance->source_dev, NfcDeviceNameTypeFull),
            "doesn't fit this card");
        break;
    case NfcMagicWrongFileUidLength: {
        size_t source_uid_len = 0;
        nfc_device_get_uid(instance->source_dev, &source_uid_len);
        // Write UID always keeps the tag's own length; a Gen1 Write checks against the scan.
        const uint8_t tag_uid_len = instance->write_uid_mode ? instance->new_uid_len :
                                                               instance->gen1_uid_len;

        magic_model_set_message(model, InkGlyphCross, "UID lengths differ", NULL, NULL);
        snprintf(model->message.line1, MAGIC_TEXT_SIZE, "Card %u bytes,", tag_uid_len);
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "file %u bytes", (unsigned)source_uid_len);
        break;
    }
    case NfcMagicWrongFileEmpty:
        magic_model_set_message(
            model, InkGlyphCross, "Empty file", "It has a UID, but no", "blocks to write");
        break;
    }
    model->left = "Back";
    model->ok = "Other file";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_wrong_card_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventOk) {
        consumed = scene_manager_previous_scene(instance->scene_manager);
    } else if(event.type == SceneManagerEventTypeBack) {
        // Not the scene below, which opens the file list again
        if(instance->write_uid_mode) {
            scene_manager_search_and_switch_to_previous_scene(
                instance->scene_manager, NfcMagicSceneWriteUidSource);
        } else {
            nfc_magic_app_switch_to_card_menu(instance);
        }
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_wrong_card_on_exit(void* context) {
    UNUSED(context);
}
