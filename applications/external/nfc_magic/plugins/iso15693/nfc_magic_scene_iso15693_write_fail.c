#include "../../nfc_magic_app_i.h"

// How a clone, wipe or Write UID of an NfcV card ended: the scene state is a
// NfcMagicIso15693WriteFailReason. A verdict has a head and two short lines, so this shows the one thing
// that matters most. Details has the rest.

// How many blocks succeeded. The two are counted independently, so this saturates at zero: they are
// unsigned, and a slip in the sweep's counts would otherwise print near 65535.
static uint16_t nfc_magic_iso15693_blocks_ok(uint16_t total, uint16_t bad) {
    return (total >= bad) ? (uint16_t)(total - bad) : 0;
}

// Is re-running the write the right next action? A run the clock cut may have left real data above the
// cut -- on a wipe that is the privacy failure the sweep exists to remove, and on a clone it is simply
// the rest of the image -- as good a claim on Retry as a card that left mid-write.
static bool
    nfc_magic_scene_iso15693_write_fail_is_retryable(NfcMagicApp* instance, uint32_t reason) {
    return reason == NfcMagicIso15693WriteFailReasonCardLost ||
           // Half a UID, most likely: the same write once more completes it
           reason == NfcMagicIso15693WriteFailReasonUidUnexpected ||
           reason == NfcMagicIso15693WriteFailReasonWipeStopped ||
           // A wipe that never learned the card's geometry sent nothing, and another try may learn it.
           (reason == NfcMagicIso15693WriteFailReasonNothingWiped &&
            instance->iso15693_result.blocks_advertised == 0) ||
           // A cut clone, which has no reason code of its own -- it stays on the ordinary partial
           // screen, so the flag is the only thing that distinguishes it there. Re-running is the only
           // thing that CAN write the blocks above the cut, which is a better claim on Retry than the
           // blocks below it have: those were tried and refused. It is not a promise, though -- see
           // pass_truncated -- and the Details note has to say so, because the button cannot.
           (reason == NfcMagicIso15693WriteFailReasonPartial &&
            instance->iso15693_result.pass_truncated);
}

// Does this outcome have anything behind "Details"? A moved UID pre-empts the partial reason, so without it
// here a wipe that also left blocks uncleared names them nowhere.
static bool
    nfc_magic_scene_iso15693_write_fail_has_details(NfcMagicApp* instance, uint32_t reason) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    switch((NfcMagicIso15693WriteFailReason)reason) {
    case NfcMagicIso15693WriteFailReasonOverCapacity:
    case NfcMagicIso15693WriteFailReasonCloneComplete:
    case NfcMagicIso15693WriteFailReasonPartial:
        // Always: it has blocks to list, or a note that the summary has no room for
    case NfcMagicIso15693WriteFailReasonWipeStopped:
        // Always: the blocks above the cut were never attempted, so they carry no bitmap bits and the
        // scroll view is the only place that fact can be stated.
        return true;
    case NfcMagicIso15693WriteFailReasonWipeUidChanged:
        return result->failed_count > 0 || result->pass_truncated;
    case NfcMagicIso15693WriteFailReasonCardLost:
        // Its counts are worth nothing: a card that left makes every later block look refused
    case NfcMagicIso15693WriteFailReasonNotMagic:
    case NfcMagicIso15693WriteFailReasonGen3:
    case NfcMagicIso15693WriteFailReasonNothingWiped:
    case NfcMagicIso15693WriteFailReasonEmptySource:
    case NfcMagicIso15693WriteFailReasonNothingCloned:
    case NfcMagicIso15693WriteFailReasonUidUnexpected:
    case NfcMagicIso15693WriteFailReasonGen1Leftover:
    case NfcMagicIso15693WriteFailReasonUidUnverifiable:
    case NfcMagicIso15693WriteFailReasonWipeComplete:
        return false;
    case NfcMagicIso15693WriteFailReasonUnset:
        break;
    }
    // No default, so -Wswitch (in -Wall, with -Werror) makes a reason added without an answer here a
    // build error. Unset, or a value outside the enum, is a caller that entered this scene without
    // setting a reason.
    furi_crash("iso15693 write-fail: no reason");
}

// Is there still a use for this card's menu? Not once the card took data or another UID, or may have: it isn't
// the one that was scanned any more, so that ends with Finish and leads to the start.
static bool
    nfc_magic_scene_iso15693_write_fail_is_finished(NfcMagicApp* instance, uint32_t reason) {
    switch((NfcMagicIso15693WriteFailReason)reason) {
    case NfcMagicIso15693WriteFailReasonOverCapacity:
    case NfcMagicIso15693WriteFailReasonCloneComplete:
    case NfcMagicIso15693WriteFailReasonWipeComplete:
    case NfcMagicIso15693WriteFailReasonPartial:
    case NfcMagicIso15693WriteFailReasonNothingCloned:
    case NfcMagicIso15693WriteFailReasonUidUnexpected:
    case NfcMagicIso15693WriteFailReasonWipeUidChanged:
        return true;
    case NfcMagicIso15693WriteFailReasonCardLost:
        return instance->iso15693_result.uid_sent;
    case NfcMagicIso15693WriteFailReasonNotMagic:
    case NfcMagicIso15693WriteFailReasonGen3:
    case NfcMagicIso15693WriteFailReasonNothingWiped:
    case NfcMagicIso15693WriteFailReasonWipeStopped:
    case NfcMagicIso15693WriteFailReasonEmptySource:
    case NfcMagicIso15693WriteFailReasonGen1Leftover:
    case NfcMagicIso15693WriteFailReasonUidUnverifiable:
        return false;
    case NfcMagicIso15693WriteFailReasonUnset:
        break;
    }
    furi_crash("iso15693 write-fail: no reason");
}

static void nfc_magic_scene_iso15693_write_fail_set_uid(MagicModel* model, const uint8_t* uid) {
    nfc_magic_text_uid(model->message.line2, MAGIC_TEXT_SIZE, uid, ISO15693_3_UID_SIZE);
}

// A clean wipe, with what it covered. The sweep's length is measured, not assumed: it stops at the
// highest block the card answered for, which can be short of the card's claim or past it, see
// blocks_advertised. So both figures, and no verdict: a card that claims 66 blocks and has 64 is a
// normal, undamaged card.
static void nfc_magic_scene_iso15693_write_fail_set_wipe_complete(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    model->title = "Wiped";
    magic_model_set_message(model, InkGlyphCheck, NULL, NULL, NULL);
    snprintf(model->message.head, MAGIC_TEXT_SIZE, "%u blocks clear", result->blocks_total);
    snprintf(
        model->message.line1, MAGIC_TEXT_SIZE, "The card claims %u.", result->blocks_advertised);
    // The wipe itself finished, only the identity check did not run
    if(!result->uid_verified) {
        strlcpy(model->message.line2, "UID not checked again", MAGIC_TEXT_SIZE);
    } else if(result->left_alone) {
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "%u can't be read", result->left_alone);
    }
}

// The clock stopped the sweep. The block it names is the cut, not blocks_total, which is a count and
// can be far below it. No "of N" either: the sweep goes past the count that the card claims, so the
// cut can be above it. Details says which side it fell on.
static void nfc_magic_scene_iso15693_write_fail_set_wipe_stopped(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    model->title = "Partly wiped";
    magic_model_set_message(model, InkGlyphCross, "Out of time", NULL, NULL);
    snprintf(model->message.line1, MAGIC_TEXT_SIZE, "Stopped at block %u.", result->cut_block);
    const uint16_t cleared =
        nfc_magic_iso15693_blocks_ok(result->blocks_total, result->failed_count);
    if(result->failed_count) {
        snprintf(
            model->message.line2,
            MAGIC_TEXT_SIZE,
            "%u clear, %u not",
            cleared,
            result->failed_count);
    } else {
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "%u clear", cleared);
    }
}

// All the data is on the card, and one note, in this order: what is left of the user's data, then the
// card's size, then what it says of itself, then a gen1 card's four registers. Details has them all.
static void nfc_magic_scene_iso15693_write_fail_set_clone_complete(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    char* line1 = model->message.line1;
    char* line2 = model->message.line2;
    if(result->residue_found) {
        strlcpy(line1, "Older data is left in", MAGIC_TEXT_SIZE);
        snprintf(
            line2, MAGIC_TEXT_SIZE, "blocks %u to %u", result->residue_first, result->residue_last);
    } else if(result->holds_more) {
        // Both are counts: a count against the top block's number would invite an off-by-one
        snprintf(line1, MAGIC_TEXT_SIZE, "The card claims %u", result->card_blocks);
        snprintf(line2, MAGIC_TEXT_SIZE, "but holds %u blocks", result->survey_top + 1);
    } else if(result->memory_differs || result->ic_ref_differs) {
        strlcpy(line1, "The card still says", MAGIC_TEXT_SIZE);
        if(result->memory_differs && result->ic_ref_differs) {
            snprintf(
                line2,
                MAGIC_TEXT_SIZE,
                "%u blocks, IC ref %02X",
                result->card_blocks,
                result->card_ic_ref);
        } else if(result->memory_differs) {
            snprintf(line2, MAGIC_TEXT_SIZE, "%u blocks", result->card_blocks);
        } else {
            snprintf(line2, MAGIC_TEXT_SIZE, "IC ref %02X", result->card_ic_ref);
        }
    } else {
        // A gen1 clone whose file reached those four with nothing there: no loss, but a reader gets
        // no block where the file had one
        strlcpy(line1, "56, 57, 62, 63 hold the", MAGIC_TEXT_SIZE);
        strlcpy(line2, "UID of Gen 1, not data", MAGIC_TEXT_SIZE);
    }
}

// Some blocks would not take, or a gen1 clone's file held data at 56/57/62/63, or the AFI/DSFID did not
// take. The counts and one qualifier, the most telling first.
static void nfc_magic_scene_iso15693_write_fail_set_partial(
    const Iso15693PollerResult* result,
    bool is_wipe,
    MagicModel* model) {
    // The empty blocks past the card's end are among those not written
    const uint16_t bad = result->failed_count + result->over_capacity;
    const uint16_t total = result->blocks_total;

    model->title = is_wipe ? "Partly wiped" : "Partly written";
    magic_model_set_message(model, InkGlyphCross, NULL, NULL, NULL);
    snprintf(
        model->message.head,
        MAGIC_TEXT_SIZE,
        "%u of %u blocks",
        nfc_magic_iso15693_blocks_ok(total, bad),
        total);
    if(bad) {
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            is_wipe ? "%u not cleared" : "%u not written",
            bad);
    } else {
        strlcpy(model->message.line1, "All data is written", MAGIC_TEXT_SIZE);
    }

    char* line2 = model->message.line2;
    if(!bad && result->gen1_data_lost) {
        // No block failed, but the four that a gen1 card has no room for were not empty in the file.
        // blocks_total leaves them out, so "60 of 60" would say that nothing is missing.
        snprintf(model->message.head, MAGIC_TEXT_SIZE, "%u blocks written", total);
        strlcpy(model->message.line1, "Its UID blocks took no", MAGIC_TEXT_SIZE);
        strlcpy(line2, "data: 56, 57, 62, 63", MAGIC_TEXT_SIZE);
    } else if(result->pass_truncated) {
        // A cut clone. First, since most of the count above is then blocks that nothing was sent to
        snprintf(line2, MAGIC_TEXT_SIZE, "Out of time at block %u", result->cut_block);
    } else if(result->capacity_confirmed && result->failed_count > 0) {
        // An unbroken run at the top of the card: it is smaller than the file
        strlcpy(line2, "The card is too small", MAGIC_TEXT_SIZE);
    } else if(result->gen1_data_lost) {
        snprintf(model->message.line1, MAGIC_TEXT_SIZE, "%u not written,", bad);
        strlcpy(line2, "nor data in UID blocks", MAGIC_TEXT_SIZE);
    } else if(result->afi_failed || result->dsfid_failed) {
        snprintf(
            line2,
            MAGIC_TEXT_SIZE,
            "%s not set",
            !result->dsfid_failed ? "AFI" :
            !result->afi_failed   ? "DSFID" :
                                    "AFI, DSFID");
    }
}

// Not one block acknowledged a zero.
static void nfc_magic_scene_iso15693_write_fail_set_nothing_wiped(
    const Iso15693PollerResult* result,
    MagicModel* model) {
    model->title = "Not wiped";
    magic_model_set_message(
        model, InkGlyphCross, "Nothing cleared", "The card refused", "every block");
    if(result->pass_truncated) {
        // A card that refuses every write but answers reads is the one the time limit is for
        snprintf(model->message.line2, MAGIC_TEXT_SIZE, "every block up to %u", result->cut_block);
    } else if(result->blocks_advertised == 0) {
        strlcpy(model->message.line1, "The card didn't tell", MAGIC_TEXT_SIZE);
        strlcpy(model->message.line2, "its size", MAGIC_TEXT_SIZE);
    }
}

// A lost card gets no other report, so what the run had already done is named here. After a UID write the
// card may answer to a new UID, and Retry cannot say so: a Write UID that did land is then refused as the
// card's own.
static void nfc_magic_scene_iso15693_write_fail_set_card_lost(
    const Iso15693PollerResult* result,
    bool is_wipe,
    MagicModel* model) {
    magic_model_set_message(
        model, InkGlyphCross, "Card removed", "Nothing was changed.", "Put it back, then retry");
    if(is_wipe) {
        model->title = result->any_cleared ? "Partly wiped" : "Not wiped";
        if(result->blocks_done) {
            strlcpy(model->message.line1, "Before the end.", MAGIC_TEXT_SIZE);
        }
    } else if(result->uid_set) {
        model->title = "Partly written";
        strlcpy(model->message.line1, "It has the file's UID,", MAGIC_TEXT_SIZE);
        strlcpy(model->message.line2, "but not all of its data", MAGIC_TEXT_SIZE);
    } else if(result->gen1_leftover) {
        strlcpy(model->message.line1, "56, 57, 62, 63 and the", MAGIC_TEXT_SIZE);
        strlcpy(model->message.line2, "UID may have changed", MAGIC_TEXT_SIZE);
    } else if(result->uid_sent) {
        strlcpy(model->message.line1, "Its UID may have", MAGIC_TEXT_SIZE);
        strlcpy(model->message.line2, "changed already", MAGIC_TEXT_SIZE);
    }
}

void nfc_magic_scene_iso15693_write_fail_on_enter(void* context) {
    NfcMagicApp* instance = context;

    const Iso15693PollerResult* result = &instance->iso15693_result;
    const bool is_wipe = (instance->iso15693_mode == NfcMagicIso15693ModeWipe);
    const uint32_t reason =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneIso15693WriteFail);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, "Not written", nfc_magic_app_get_card_name(instance));
    switch((NfcMagicIso15693WriteFailReason)reason) {
    case NfcMagicIso15693WriteFailReasonWipeComplete:
        nfc_magic_scene_iso15693_write_fail_set_wipe_complete(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonWipeStopped:
        nfc_magic_scene_iso15693_write_fail_set_wipe_stopped(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonCloneComplete:
        model->title = "Written";
        magic_model_set_message(
            model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
        nfc_magic_scene_iso15693_write_fail_set_clone_complete(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonOverCapacity:
        // The file is larger than the card, and what didn't fit was empty
        model->title = "Written";
        magic_model_set_message(
            model, InkGlyphCheck, furi_string_get_cstr(instance->file_name), NULL, NULL);
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            "Fits %u of %u blocks,",
            nfc_magic_iso15693_blocks_ok(result->blocks_total, result->over_capacity),
            result->blocks_total);
        snprintf(
            model->message.line2, MAGIC_TEXT_SIZE, "the top %u were empty", result->over_capacity);
        break;
    case NfcMagicIso15693WriteFailReasonPartial:
        nfc_magic_scene_iso15693_write_fail_set_partial(result, is_wipe, model);
        break;
    case NfcMagicIso15693WriteFailReasonNothingWiped:
        nfc_magic_scene_iso15693_write_fail_set_nothing_wiped(result, model);
        break;
    case NfcMagicIso15693WriteFailReasonNothingCloned:
        // A reader that asks only for the UID takes the card, one that reads its memory does not
        model->title = "Partly written";
        magic_model_set_message(model, InkGlyphCross, "Only the UID", "No block took data", NULL);
        break;
    case NfcMagicIso15693WriteFailReasonWipeUidChanged:
        // Without the UID it answers to now the card is as good as lost. Blocks can be left uncleared
        // too, so the counts come first.
        model->title = (result->failed_count || result->pass_truncated) ? "Partly wiped" : "Wiped";
        magic_model_set_message(model, InkGlyphUnknown, "The UID changed", NULL, NULL);
        snprintf(
            model->message.line1,
            MAGIC_TEXT_SIZE,
            "%u of %u clear. UID:",
            nfc_magic_iso15693_blocks_ok(result->blocks_total, result->failed_count),
            result->blocks_total);
        nfc_magic_scene_iso15693_write_fail_set_uid(model, result->uid_readback);
        break;
    case NfcMagicIso15693WriteFailReasonUidUnexpected:
        // It did respond to a magic command, so it is magic, see uid_unexpected
        model->title = "Wrong UID";
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            (instance->iso15693_mode == NfcMagicIso15693ModeWriteUid) ? "Not the one you set" :
                                                                        "Not the file's UID",
            "It is magic, but now",
            NULL);
        nfc_magic_scene_iso15693_write_fail_set_uid(model, result->uid_readback);
        break;
    case NfcMagicIso15693WriteFailReasonGen1Leftover:
        magic_model_set_message(
            model,
            InkGlyphCross,
            "Its UID can't change",
            "Blocks 56, 57, 62, 63",
            "may not be blank now");
        break;
    case NfcMagicIso15693WriteFailReasonUidUnverifiable:
        // Any tag passes a read-back of the UID it already has, see uid_unverifiable
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            "Same UID as before",
            "It would prove nothing.",
            "Try another one");
        break;
    case NfcMagicIso15693WriteFailReasonEmptySource:
        magic_model_set_message(model, InkGlyphCross, "Empty file", "It has no data blocks", NULL);
        break;
    case NfcMagicIso15693WriteFailReasonCardLost:
        nfc_magic_scene_iso15693_write_fail_set_card_lost(result, is_wipe, model);
        break;
    case NfcMagicIso15693WriteFailReasonNotMagic:
        magic_model_set_message(
            model,
            InkGlyphCross,
            "Its UID can't change",
            result->gen2_answered ? "It took the command," : "Most likely not magic.",
            result->gen2_answered ? "but kept its UID" : "Nothing was changed");
        break;
    case NfcMagicIso15693WriteFailReasonGen3:
        if(is_wipe) model->title = "Not wiped";
        magic_model_set_message(
            model, InkGlyphCross, "Gen 3 card", "Not supported yet.", "Nothing was changed");
        break;
    case NfcMagicIso15693WriteFailReasonUnset:
        furi_crash("iso15693 write-fail: no reason");
    }

    // The tone has to agree with the verdict, a cut sweep's included
    const bool is_success = (model->message.glyph == InkGlyphCheck);
    model->left = nfc_magic_scene_iso15693_write_fail_is_finished(instance, reason) ? "Finish" :
                                                                                      "Back";
    if(nfc_magic_scene_iso15693_write_fail_is_retryable(instance, reason)) model->ok = "Retry";
    if(nfc_magic_scene_iso15693_write_fail_has_details(instance, reason)) model->right = "Details";
    nfc_magic_app_show_screen(instance);

    notification_message(
        instance->notifications, is_success ? &sequence_success : &sequence_error);
}

bool nfc_magic_scene_iso15693_write_fail_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventOk) {
        // Retry: back to the write scene, which re-runs the write on enter.
        consumed = scene_manager_previous_scene(instance->scene_manager);
    } else if(event.type == SceneManagerEventTypeCustom && event.event == MagicViewEventRight) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneIso15693PartialDetails);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        const uint32_t reason =
            scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneIso15693WriteFail);
        if(nfc_magic_scene_iso15693_write_fail_is_finished(instance, reason)) {
            nfc_magic_app_switch_to_start(instance);
        } else {
            nfc_magic_app_switch_to_card_menu(instance);
        }
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_iso15693_write_fail_on_exit(void* context) {
    // The scene state stays: the "Details" round-trip comes back here and has to find the reason.
    UNUSED(context);
}
