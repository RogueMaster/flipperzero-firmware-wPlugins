#include "../nfc_magic_app_i.h"

// Every operation that ended without its result. A clone, wipe or UID write of an NfcV card has a scene of
// its own, and comes here only when no card was found. The scene state is a NfcMagicFailReason.

typedef struct {
    const char* title;
    const char* head;
    const char* line1;
    const char* line2;
    bool no_retry;
    bool no_card; // it isn't about the card, and there may not have been one yet
} NfcMagicFailText;

static const NfcMagicFailText nfc_magic_fail_texts[NfcMagicFailReasonNum] = {
    [NfcMagicFailReasonWrite] =
        {
            .title = "Not written",
            .head = "Write stopped",
            .line1 = "Hold the same card",
            .line2 = "to the back, then retry",
        },
    [NfcMagicFailReasonWriteCardLost] =
        {
            .title = "Not written",
            .head = "Card removed",
            .line1 = "Nothing was written.",
            .line2 = "Put it back, then retry",
        },
    [NfcMagicFailReasonWriteNoKeys] =
        {
            .title = "Not written",
            .head = "No keys found",
            .line1 = "Nothing was changed",
        },
    [NfcMagicFailReasonWriteNoBlocks] =
        {
            .title = "Not written",
            .head = "No open block",
            .line1 = "No key, locked, no data",
            .line2 = "or not on the card",
        },
    // One that stopped partway can leave the UID and a BCC out of step. Writing it again to the same
    // card puts both right.
    [NfcMagicFailReasonWriteUid] =
        {
            .title = "UID not written",
            .head = "Write stopped",
            .line1 = "Hold the same card",
            .line2 = "to the back, then retry",
        },
    [NfcMagicFailReasonWriteUidMaybeNotMagic] =
        {
            .title = "UID not written",
            .head = "Not a magic card?",
            .line1 = "Or it moved. Retry with",
            .line2 = "the same card",
        },
    [NfcMagicFailReasonUidNotRead] =
        {
            .title = "UID not written",
            .head = "Sector 0 stays shut",
            .line1 = "None of the found keys",
            .line2 = "can read it",
        },
    [NfcMagicFailReasonUidLocked] =
        {
            .title = "UID not written",
            .head = "Block 0 is locked",
            .line1 = "No key that was found",
            .line2 = "may write it",
        },
    [NfcMagicFailReasonUidWrongCard] =
        {
            .title = "UID not written",
            .head = "Another card",
            .line1 = "Hold the card you",
            .line2 = "scanned, then retry",
        },
    [NfcMagicFailReasonWipe] =
        {
            .title = "Not wiped",
            .head = "Wipe stopped",
            .line1 = "Hold the same card",
            .line2 = "to the back, then retry",
        },
    [NfcMagicFailReasonWipeCardLost] =
        {
            .title = "Not wiped",
            .head = "Card removed",
            .line1 = "Nothing was wiped.",
            .line2 = "Put it back, then retry",
        },
    [NfcMagicFailReasonWipeNoKeys] =
        {
            .title = "Not wiped",
            .head = "No keys found",
            .line1 = "Nothing was changed",
        },
    [NfcMagicFailReasonWipeNoBlocks] =
        {
            .title = "Not wiped",
            .head = "No open block",
            .line1 = "Each block is locked",
            .line2 = "or has no key",
        },
    [NfcMagicFailReasonDump] =
        {
            .title = "Not read",
            .head = "Reading stopped",
            .line1 = "Hold the same card",
            .line2 = "to the back, then retry",
        },
    [NfcMagicFailReasonSave] =
        {
            .title = "Not saved",
            .head = "SD card error",
            .line1 = "Check the SD card,",
            .line2 = "then retry",
        },
    [NfcMagicFailReasonGen4] =
        {
            .title = "No answer",
            .head = "Not a Gen 4 card?",
            .line1 = "Or it needs another",
            .line2 = "password",
        },
    [NfcMagicFailReasonGen4Password] =
        {
            .title = "Password not set",
            .head = "No answer",
            .line1 = "Hold the same card",
            .line2 = "to the back, then retry",
        },
    // Sending a wrong password again uses up the tries the card allows, so there is no retry here.
    // The way on is the menu, where the password can be typed again.
    [NfcMagicFailReasonUnlock] =
        {
            .title = "Not unlocked",
            .head = "Wrong password?",
            .line1 = "Or the card moved.",
            .line2 = "Nothing was changed",
            .no_retry = true,
        },
    [NfcMagicFailReasonNoNfcV] =
        {
            .title = "No card found",
            .head = "No NfcV answered",
            .line1 = "Hold the card flat",
            .line2 = "to the back, then retry",
        },
    // The remote screen on a phone or a PC takes a good part of the memory
    [NfcMagicFailReasonNoMemory] =
        {
            .title = "Not loaded",
            .head = "Not enough memory",
            .line1 = "Disconnect the phone",
            .line2 = "or the PC, then retry",
            .no_card = true,
        },
    [NfcMagicFailReasonNoPlugin] =
        {
            .title = "Not loaded",
            .head = "App is incomplete",
            .line1 = "Open the app again,",
            .line2 = "or install it again",
            .no_retry = true,
            .no_card = true,
        },
};

void nfc_magic_scene_fail_on_enter(void* context) {
    NfcMagicApp* instance = context;

    notification_message(instance->notifications, &sequence_error);

    const uint32_t reason =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneFail);
    furi_check(reason < NfcMagicFailReasonNum);
    const NfcMagicFailText* text = &nfc_magic_fail_texts[reason];
    MagicModel* model = nfc_magic_app_open_screen(
        instance,
        MagicScreenMessage,
        text->title,
        text->no_card ? NULL : nfc_magic_app_get_card_name(instance));
    magic_model_set_message(model, InkGlyphCross, text->head, text->line1, text->line2);
    if(instance->gen2_card_changed &&
       (reason == NfcMagicFailReasonWriteCardLost || reason == NfcMagicFailReasonWipeCardLost)) {
        // No block counts as written, but a locked sector had its access bits reset for that, or the answer
        // to a write got lost
        strlcpy(model->message.line1, "It may have changed.", MAGIC_TEXT_SIZE);
    }
    model->left = "Back";
    if(!text->no_retry) model->ok = "Retry";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_fail_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventOk) {
        consumed = nfc_magic_app_retry(instance);
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_card_menu(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_fail_on_exit(void* context) {
    UNUSED(context);
}
