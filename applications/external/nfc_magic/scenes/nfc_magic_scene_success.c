#include "../nfc_magic_app_i.h"

// The scene state is a NfcMagicSuccess.

static void nfc_magic_scene_success_set_write(NfcMagicApp* instance, MagicModel* model) {
    const bool is_iso15693 = (instance->protocol == NfcMagicProtocolIso15693);
    const uint16_t count = is_iso15693 ? instance->iso15693_result.blocks_total :
                                         nfc_magic_app_get_source_size(instance);
    magic_model_set_message(
        model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
    snprintf(
        model->message.line1,
        MAGIC_TEXT_SIZE,
        "All %u %s",
        count,
        nfc_magic_text_unit(nfc_magic_app_is_source_in_pages(instance), count));

    size_t uid_len = 0;
    const uint8_t* uid = nfc_device_get_uid(instance->source_dev, &uid_len);
    char uid_text[NFC_MAGIC_TEXT_UID_SIZE];
    nfc_magic_text_uid_short(uid_text, sizeof(uid_text), uid, uid_len);
    // An 8-byte one needs the whole line
    snprintf(model->message.line2, MAGIC_TEXT_SIZE, is_iso15693 ? "%s" : "UID %s", uid_text);
}

static void nfc_magic_scene_success_set_write_uid(NfcMagicApp* instance, MagicModel* model) {
    if(instance->protocol == NfcMagicProtocolIso15693) {
        magic_model_set_message(
            model,
            InkGlyphCheck,
            instance->iso15693_result.used_gen1 ? "It is a Gen 1 card" : "It is a Gen 2 card",
            "Its UID is now",
            NULL);
        nfc_magic_text_uid(
            model->message.line2,
            MAGIC_TEXT_SIZE,
            instance->iso15693_target_uid,
            ISO15693_3_UID_SIZE);
        return;
    }

    magic_model_set_message(model, InkGlyphCheck, NULL, NULL, NULL);
    nfc_magic_text_uid_short(
        model->message.head, MAGIC_TEXT_SIZE, instance->new_uid, instance->new_uid_len);

    char* free_line = model->message.line1;
    if(instance->card_uid_len == instance->new_uid_len) {
        char uid_text[NFC_MAGIC_TEXT_UID_SIZE];
        nfc_magic_text_uid_end(
            uid_text, sizeof(uid_text), instance->card_uid, instance->card_uid_len);
        snprintf(model->message.line1, MAGIC_TEXT_SIZE, "was %s", uid_text);
        free_line = model->message.line2;
    }
    if(instance->protocol == NfcMagicProtocolGen4) {
        strlcpy(free_line, "Shadow mode is off", MAGIC_TEXT_SIZE);
    }
}

static void nfc_magic_scene_success_set_wipe(NfcMagicApp* instance, MagicModel* model) {
    if(instance->protocol == NfcMagicProtocolGen4) {
        magic_model_set_message(
            model, InkGlyphCheck, "Blank card", "UID 00 01 02 03", "Password 00 00 00 00");
        return;
    }
    magic_model_set_message(model, InkGlyphCheck, "Blank card", NULL, "UID is all zeros");
    snprintf(
        model->message.line1,
        MAGIC_TEXT_SIZE,
        "All %u %s",
        instance->write_progress_total,
        nfc_magic_text_unit(
            instance->protocol == NfcMagicProtocolUscuidUl, instance->write_progress_total));
}

static void nfc_magic_scene_success_set_dump(NfcMagicApp* instance, MagicModel* model) {
    magic_model_set_message(
        model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
    snprintf(
        model->message.line1, MAGIC_TEXT_SIZE, "All %u blocks", instance->write_progress_total);
    char uid_text[NFC_MAGIC_TEXT_UID_SIZE];
    nfc_magic_text_uid_short(
        uid_text, sizeof(uid_text), instance->card_uid, instance->card_uid_len);
    if(instance->card_uid_len) {
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "UID %s", uid_text);
    }
}

static void nfc_magic_scene_success_set_gen4(NfcMagicApp* instance, MagicModel* model) {
    switch(instance->gen4_action) {
    case NfcMagicGen4ActionReset:
        model->title = "Reset";
        magic_model_set_message(
            model, InkGlyphCheck, "Default settings", "Password 00 00 00 00", NULL);
        break;
    case NfcMagicGen4ActionSetPassword:
        model->title = "Password set";
        magic_model_set_message(model, InkGlyphCheck, NULL, "The card asks for it", "from now on");
        nfc_magic_text_uid(
            model->message.head,
            MAGIC_TEXT_SIZE,
            instance->gen4_password_new.bytes,
            GEN4_PASSWORD_LEN);
        break;
    case NfcMagicGen4ActionSetShadowMode:
        model->title = "Shadow mode set";
        magic_model_set_message(
            model,
            InkGlyphCheck,
            nfc_magic_text_shadow_mode(instance->gen4_shadow_mode),
            NULL,
            NULL);
        break;
    case NfcMagicGen4ActionSetDirectWrite: {
        const bool is_on = (instance->gen4_direct_write == Gen4DirectWriteBlock0ModeEnabled);
        model->title = "Direct write set";
        magic_model_set_message(
            model,
            InkGlyphCheck,
            nfc_magic_text_direct_write(instance->gen4_direct_write),
            is_on ? "Block 0 can be written" : "Block 0 needs a magic",
            is_on ? "like on a Gen 2 card" : "command");
        break;
    }
    case NfcMagicGen4ActionGetInfo:
        furi_crash("Info has its own screen");
    }
}

void nfc_magic_scene_success_on_enter(void* context) {
    NfcMagicApp* instance = context;

    notification_message(instance->notifications, &sequence_success);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, NULL, nfc_magic_app_get_card_name(instance));
    const NfcMagicSuccess success =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneSuccess);
    switch(success) {
    case NfcMagicSuccessWrite:
        model->title = "Written";
        nfc_magic_scene_success_set_write(instance, model);
        break;
    case NfcMagicSuccessWriteUid:
        model->title = "UID written";
        nfc_magic_scene_success_set_write_uid(instance, model);
        break;
    case NfcMagicSuccessWipe:
        model->title = "Wiped";
        nfc_magic_scene_success_set_wipe(instance, model);
        break;
    case NfcMagicSuccessDump:
        model->title = "Saved";
        nfc_magic_scene_success_set_dump(instance, model);
        break;
    case NfcMagicSuccessGen4:
        nfc_magic_scene_success_set_gen4(instance, model);
        break;
    }
    model->left = "Finish";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_success_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_success_on_exit(void* context) {
    UNUSED(context);
}
