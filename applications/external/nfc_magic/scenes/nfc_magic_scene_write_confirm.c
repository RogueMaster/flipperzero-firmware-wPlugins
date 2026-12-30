#include "../nfc_magic_app_i.h"
#include "../helpers/nfc_magic_plan.h"

// The question before a file is written. With nothing to warn about OK writes. Blocks that will keep
// what the card has now turn that into a hold, with every reason for them on the screen.

// For a file whose block 0 can't be written. A Gen 4 card still takes the length and the type of its UID
// from the file, so it answers to another one unless it has both already.
static bool nfc_magic_scene_write_confirm_keeps_uid(const NfcMagicApp* instance, size_t uid_len) {
    if(instance->protocol != NfcMagicProtocolGen4) return true;

    const Gen4Config* config = &instance->gen4_data->config;
    return config->data_parsed.protocol == Gen4ProtocolMfClassic &&
           gen4_config_get_write_uid_len(config) == uid_len;
}

// The two rows under the file name. One reason has room for its own numbers, several share them.
static void nfc_magic_scene_write_confirm_set_warnings(
    const NfcMagicApp* instance,
    MagicModel* model,
    const MfcWritePlan* plan,
    bool uid_may_stay) {
    const uint16_t kept = mfc_write_plan_get_kept(plan);
    const char* unit = nfc_magic_text_unit(nfc_magic_app_is_source_in_pages(instance), kept);
    char text[MAGIC_TEXT_SIZE];

    const char* reasons[4];
    uint8_t count = 0;
    if(plan->blocks_no_key) reasons[count++] = "No key";
    if(plan->blocks_locked) reasons[count++] = "Locked";
    if(plan->blocks_not_in_file) reasons[count++] = "File gaps";
    if(plan->blocks_not_on_card) reasons[count++] = "Too small";

    if(count == 1) {
        char note[MAGIC_TEXT_SIZE] = "The old data stays there";
        if(plan->blocks_locked) {
            snprintf(text, sizeof(text), "Access bits lock %u %s", kept, unit);
        } else if(plan->blocks_not_in_file) {
            snprintf(text, sizeof(text), "%u %s not in the file", kept, unit);
        } else if(plan->blocks_not_on_card) {
            snprintf(text, sizeof(text), "%u %s don't fit", kept, unit);
            strlcpy(note, "The card is too small", sizeof(note));
        } else if(uid_may_stay) {
            snprintf(text, sizeof(text), "No key for %u %s", kept, unit);
        } else {
            snprintf(
                text,
                sizeof(text),
                "No key for %u sector%s",
                plan->sectors_no_key,
                (plan->sectors_no_key == 1) ? "" : "s");
            snprintf(note, sizeof(note), "%u %s won't be written", kept, unit);
        }
        if(uid_may_stay) strlcpy(note, "Some cards keep the old UID", sizeof(note));
        magic_model_set_row(model, 1, MagicFormRowWarning, text, NULL);
        magic_model_set_row(model, 2, MagicFormRowNote, note, NULL);
        return;
    }

    magic_model_set_row(model, 1, MagicFormRowWarning, reasons[0], reasons[1]);
    if(count == 2) {
        snprintf(
            text,
            sizeof(text),
            uid_may_stay ? "%u left out, UID may stay" : "%u %s won't be written",
            kept,
            unit);
        magic_model_set_row(model, 2, MagicFormRowNote, text, NULL);
        return;
    }
    snprintf(text, sizeof(text), "Skips %u", kept);
    if(count == 3) {
        magic_model_set_row(model, 2, MagicFormRowWarning, reasons[2], text);
    } else {
        // The count needs a place too, so the two that a key could change share one
        magic_model_set_row(model, 1, MagicFormRowWarning, "No access", reasons[2]);
        magic_model_set_row(model, 2, MagicFormRowWarning, reasons[3], text);
    }
}

void nfc_magic_scene_write_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;

    size_t uid_len = 0;
    const uint8_t* uid = nfc_device_get_uid(instance->source_dev, &uid_len);
    char uid_text[NFC_MAGIC_TEXT_UID_SIZE];

    MfcWritePlan plan = nfc_magic_plan_make(instance, false);
    // The password pages are left out of nearly every dump, so only the result tells
    if(nfc_magic_app_is_only_password_missing(instance)) plan.blocks_not_in_file = 0;

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenForm, "Write?", nfc_magic_app_get_card_name(instance));
    magic_model_set_row(
        model, 0, MagicFormRowFile, furi_string_get_cstr(instance->file_name), NULL);
    if(mfc_write_plan_get_kept(&plan)) {
        // The new UID takes the card's name's place
        const bool is_uid_written = (nfc_magic_plan_get_block(instance, false, 0) == MfcBlockOk);
        nfc_magic_text_uid_end(uid_text, sizeof(uid_text), uid, uid_len);
        snprintf(
            model->info,
            sizeof(model->info),
            "UID %s",
            is_uid_written                                             ? uid_text :
            nfc_magic_scene_write_confirm_keeps_uid(instance, uid_len) ? "stays" :
                                                                         "changes");
        // Whether block 0 can be written shows only afterwards, except on a card that proved to be
        // Gen 2
        nfc_magic_scene_write_confirm_set_warnings(
            instance, model, &plan, is_uid_written && instance->protocol != NfcMagicProtocolGen2);
        model->hold_key = InputKeyOk;
        model->hold_action = "Write";
    } else {
        nfc_magic_text_uid_short(uid_text, sizeof(uid_text), uid, uid_len);
        magic_model_set_row(model, 1, MagicFormRowFact, "New UID", uid_text);
        magic_model_set_row(model, 2, MagicFormRowNote, "Some cards keep the old UID", NULL);
        model->left = "Back";
        model->ok = "Write";
    }
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_write_confirm_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom &&
       (event.event == MagicViewEventOk || event.event == MagicViewEventHeld)) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        if(nfc_magic_app_has_keys(instance)) {
            // The scene below is the key search, which would start again
            nfc_magic_app_switch_to_card_menu(instance);
        } else {
            scene_manager_previous_scene(instance->scene_manager);
        }
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_write_confirm_on_exit(void* context) {
    UNUSED(context);
}
