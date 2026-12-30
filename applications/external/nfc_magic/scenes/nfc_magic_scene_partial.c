#include "../nfc_magic_app_i.h"
#include "../helpers/nfc_magic_partial.h"

// A write or wipe that is over but left something as it was: blocks it could not write, or blocks
// that the file does not have. How many, and the main reason. Details names them.

void nfc_magic_scene_partial_on_enter(void* context) {
    NfcMagicApp* instance = context;

    NfcMagicPartial partial;
    nfc_magic_partial_get(instance, &partial);
    const uint16_t kept = partial.kept;
    const uint16_t total = partial.plan.blocks_total;
    const char* unit = nfc_magic_text_unit(partial.is_pages, total);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, NULL, nfc_magic_app_get_card_name(instance));
    if(partial.failed == 0) {
        // Everything the file has is on the card
        notification_message(instance->notifications, &sequence_success);
        model->title = "Written";
        magic_model_set_message(
            model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
        snprintf(model->message.line1, MAGIC_TEXT_SIZE, "%u of %u %s,", total - kept, total, unit);
        snprintf(
            model->message.line2,
            MAGIC_TEXT_SIZE,
            (kept == 1) ? "%u is not in the file" : "%u are not in the file",
            kept);
    } else {
        notification_message(instance->notifications, &sequence_semi_success);
        model->title = partial.is_wipe ? "Partly wiped" : "Partly written";
        magic_model_set_message(model, InkGlyphCross, NULL, NULL, NULL);
        snprintf(model->message.head, MAGIC_TEXT_SIZE, "%u of %u %s", total - kept, total, unit);
        // Blocks that the card doesn't have can't keep anything
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            partial.plan.blocks_not_on_card ? "%u not written" :
            (kept == 1)                     ? "%u keeps the old data" :
                                              "%u keep the old data",
            kept);
        nfc_magic_partial_get_reason(&partial, model->message.line2, MAGIC_TEXT_SIZE);
        const uint16_t gaps = partial.plan.blocks_not_in_file;
        if(partial.is_pages && gaps && !partial.is_card_lost) {
            // Two reasons, and Details can't add to them, so each gets its own number
            snprintf(
                model->message.line1, MAGIC_TEXT_SIZE, "%u failed, or card gone", partial.failed);
            snprintf(
                model->message.line2,
                MAGIC_TEXT_SIZE,
                (gaps == 1) ? "%u is not in the file" : "%u are not in the file",
                gaps);
        }
    }
    model->left = "Finish";
    model->right = "Details";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_partial_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventRight) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicScenePartialDetails);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_partial_on_exit(void* context) {
    UNUSED(context);
}
