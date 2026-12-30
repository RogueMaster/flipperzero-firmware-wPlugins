#include "../../nfc_magic_app_i.h"
#include "../../magic/protocols/iso15693/iso15693_poller.h"

// The clone, the wipe and the Write UID of an NfcV card, iso15693_mode says which.

// Our iso15693 poller has a simpler event callback than the SDK-style pollers of the other cards. Map its
// outcome onto the shared write events.
static void
    nfc_magic_scene_iso15693_write_poller_callback(Iso15693PollerEvent event, void* context) {
    NfcMagicApp* instance = context;

    // Before every event, terminal or not: the result screens read this copy, a lost card's included,
    // since it may already have had its UID written.
    iso15693_poller_get_result(instance->iso15693_poller, &instance->iso15693_result);

    // No default, so -Wswitch makes an event added without a mapping a build error.
    uint32_t custom_event = NfcMagicCustomEventWorkerFail;
    switch(event) {
    case Iso15693PollerEventCardDetected:
        // First activation: the screen goes from the request for the card to "Writing" (mirrors the
        // other magic pollers, which all emit a card-detected event).
        custom_event = NfcMagicCustomEventCardDetected;
        break;
    case Iso15693PollerEventWriteProgress:
        // Same live counter the USCUID-UL clone has: the scene's tick draws it.
        instance->write_progress_current = instance->iso15693_result.blocks_done;
        instance->write_progress_total = instance->iso15693_result.blocks_total;
        return;
    case Iso15693PollerEventSuccess:
        custom_event = NfcMagicCustomEventWorkerSuccess;
        break;
    case Iso15693PollerEventPartial:
        custom_event = NfcMagicCustomEventWorkerPartial;
        break;
    case Iso15693PollerEventCardLost:
        custom_event = NfcMagicCustomEventCardLost;
        break;
    case Iso15693PollerEventFail:
        custom_event = NfcMagicCustomEventWorkerFail;
        break;
    }
    view_dispatcher_send_custom_event(instance->view_dispatcher, custom_event);
}

// A retry can end with a Back to the menu or to the questions, and those show the UID of the card.
static void nfc_magic_scene_iso15693_write_update_card_uid(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    if(result->uid_set || result->uid_unexpected || result->uid_changed ||
       result->uid_unverifiable) {
        memcpy(instance->card_uid, result->uid_readback, ISO15693_3_UID_SIZE);
        instance->card_uid_len = ISO15693_3_UID_SIZE;
    } else if(result->uid_sent) {
        instance->card_uid_len = 0; // the card left before it could be asked
    }
}

// Every ISO15693 outcome but a plain Success ends on the same result screen, told which one it is
// through its scene state.
static void nfc_magic_scene_iso15693_write_show_result(
    NfcMagicApp* instance,
    NfcMagicIso15693WriteFailReason reason) {
    scene_manager_set_scene_state(instance->scene_manager, NfcMagicSceneIso15693WriteFail, reason);
    scene_manager_next_scene(instance->scene_manager, NfcMagicSceneIso15693WriteFail);
}

static void nfc_magic_scene_iso15693_write_show_progress(NfcMagicApp* instance) {
    switch(instance->iso15693_mode) {
    case NfcMagicIso15693ModeWriteUid:
        nfc_magic_app_show_progress(instance, "Writing the UID", NULL, false);
        break;
    case NfcMagicIso15693ModeWipe:
        nfc_magic_app_show_progress(
            instance, "Wiping", nfc_magic_app_get_card_name(instance), false);
        break;
    case NfcMagicIso15693ModeClone:
        nfc_magic_app_show_progress(
            instance, "Writing", furi_string_get_cstr(instance->file_name), false);
        break;
    }
}

static void nfc_magic_scene_iso15693_write_show_success(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    const bool is_write_uid = (instance->iso15693_mode == NfcMagicIso15693ModeWriteUid);
    // Three ISO15693 successes carry information the plain success screen has nowhere to put: a clone whose
    // file was larger than the card (empty over-capacity, no data lost), a clone that ends with a note, all
    // listed at NfcMagicIso15693WriteFailReasonCloneComplete, and any wipe, whose sweep length is measured, so
    // a run that stopped short of the card's claim and one that covered it would otherwise look the same.
    const bool clone_notes = result->residue_found || result->holds_more ||
                             result->memory_differs || result->ic_ref_differs ||
                             result->gen1_blocks_skipped;
    if(instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        nfc_magic_scene_iso15693_write_show_result(
            instance, NfcMagicIso15693WriteFailReasonWipeComplete);
    } else if(clone_notes) {
        nfc_magic_scene_iso15693_write_show_result(
            instance, NfcMagicIso15693WriteFailReasonCloneComplete);
    } else if(result->over_capacity > 0) {
        nfc_magic_scene_iso15693_write_show_result(
            instance, NfcMagicIso15693WriteFailReasonOverCapacity);
    } else {
        nfc_magic_app_show_success(
            instance, is_write_uid ? NfcMagicSuccessWriteUid : NfcMagicSuccessWrite);
    }
}

static void nfc_magic_scene_iso15693_write_show_partial(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    // Order is a priority: a moved UID outranks a cut sweep, which outranks ordinary block failures. All
    // three are Partial to the poller; they differ in what the user most needs told, and in Retry, which a
    // wipe that moved the UID doesn't get even when it was cut: another one is another pass over the very
    // blocks that moved it.
    NfcMagicIso15693WriteFailReason reason;
    if(result->uid_changed) {
        reason = NfcMagicIso15693WriteFailReasonWipeUidChanged;
    } else if(result->pass_truncated && instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        // Mode-gated because a clone's data pass sets pass_truncated too, and
        // WipeStopped's screen is wipe-specific down to its wording. A cut clone stays on
        // the ordinary partial screen and is qualified there.
        reason = NfcMagicIso15693WriteFailReasonWipeStopped;
    } else {
        reason = NfcMagicIso15693WriteFailReasonPartial;
    }
    nfc_magic_scene_iso15693_write_show_result(instance, reason);
}

static void nfc_magic_scene_iso15693_write_show_fail(NfcMagicApp* instance) {
    const Iso15693PollerResult* result = &instance->iso15693_result;
    // Order matters throughout: an empty source would satisfy the all-rejected test trivially, and the
    // first ones cut across every mode.
    NfcMagicIso15693WriteFailReason reason;
    if(result->gen3) {
        reason = NfcMagicIso15693WriteFailReasonGen3;
    } else if(result->uid_unverifiable) {
        // Write UID asked for the UID the card already has, so nothing was sent.
        reason = NfcMagicIso15693WriteFailReasonUidUnverifiable;
    } else if(result->uid_unexpected) {
        // The UID moved, just not to what was asked for. Ahead of every mode-specific
        // reason below, because it is the one Fail that proves the card IS magic.
        reason = NfcMagicIso15693WriteFailReasonUidUnexpected;
    } else if(result->gen1_leftover) {
        reason = NfcMagicIso15693WriteFailReasonGen1Leftover;
    } else if(instance->iso15693_mode == NfcMagicIso15693ModeWriteUid) {
        // A Write UID has no source blocks, so blocks_total is 0 for an unrelated reason
        // and must not fall through to the empty-source test below.
        reason = NfcMagicIso15693WriteFailReasonNotMagic;
    } else if(instance->iso15693_mode == NfcMagicIso15693ModeWipe) {
        reason = NfcMagicIso15693WriteFailReasonNothingWiped;
    } else if(result->blocks_total == 0) {
        reason = NfcMagicIso15693WriteFailReasonEmptySource;
    } else if(result->failed_count >= result->blocks_total) {
        reason = NfcMagicIso15693WriteFailReasonNothingCloned;
    } else {
        reason = NfcMagicIso15693WriteFailReasonNotMagic;
    }
    nfc_magic_scene_iso15693_write_show_result(instance, reason);
}

void nfc_magic_scene_iso15693_write_on_enter(void* context) {
    NfcMagicApp* instance = context;

    instance->write_progress_current = 0;
    instance->write_progress_total = 0; // the poller tells

    // A Write UID doesn't need the card that was scanned
    nfc_magic_app_show_card_search(
        instance, instance->iso15693_mode != NfcMagicIso15693ModeWriteUid);
    nfc_magic_app_blink_start(instance);

    instance->iso15693_poller = iso15693_poller_alloc(instance->nfc);
    switch(instance->iso15693_mode) {
    case NfcMagicIso15693ModeWriteUid:
        iso15693_poller_start_write_uid(
            instance->iso15693_poller,
            instance->iso15693_target_uid,
            nfc_magic_scene_iso15693_write_poller_callback,
            instance);
        break;
    case NfcMagicIso15693ModeWipe:
        iso15693_poller_start_wipe(
            instance->iso15693_poller, nfc_magic_scene_iso15693_write_poller_callback, instance);
        break;
    case NfcMagicIso15693ModeClone:
        iso15693_poller_start_clone(
            instance->iso15693_poller,
            nfc_device_get_data(instance->source_dev, NfcProtocolIso15693_3),
            nfc_magic_scene_iso15693_write_poller_callback,
            instance);
        break;
    }
}

bool nfc_magic_scene_iso15693_write_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
        if(event.event != NfcMagicCustomEventCardDetected) {
            nfc_magic_scene_iso15693_write_update_card_uid(instance);
        }
        if(event.event == NfcMagicCustomEventCardDetected) {
            nfc_magic_scene_iso15693_write_show_progress(instance);
        } else if(event.event == NfcMagicCustomEventCardLost) {
            if(instance->iso15693_result.not_found) {
                nfc_magic_app_show_fail(instance, NfcMagicFailReasonNoNfcV);
            } else {
                nfc_magic_scene_iso15693_write_show_result(
                    instance, NfcMagicIso15693WriteFailReasonCardLost);
            }
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            nfc_magic_scene_iso15693_write_show_success(instance);
        } else if(event.event == NfcMagicCustomEventWorkerPartial) {
            nfc_magic_scene_iso15693_write_show_partial(instance);
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_scene_iso15693_write_show_fail(instance);
        } else {
            consumed = false;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        nfc_magic_app_update_progress(instance);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        // Once a card has been found, Back is swallowed until the poller reports an outcome.
        //
        // Back cannot abort a write: leaving this scene runs on_exit -> iso15693_poller_stop ->
        // furi_thread_join, which waits for the worker to finish whatever it is doing. Measured on
        // an ISO15693 wipe: the key-down arrives, the GUI thread sits in the join, the worker runs
        // the sweep to completion, and only then does the view change. So the write happens either
        // way; leaving would only discard the report.
        //
        // Worse for a clone, which power-cycles the card between the UID and the data. A Back in that gap
        // would leave the card with a new UID and none of the file, and would not say so.
        //
        // Swallowing Back is only safe where the write is guaranteed to report an outcome. Here it is:
        // once a card is found every callback reaches the write step, whose passes are time-limited and
        // whose verify states give up after ISO15693_POLLER_VERIFY_POLLS.
        //
        // The search for the card is untouched: nothing has been written then, and the poller looks for a
        // stop once more just before its first write, so Back still leaves. Any terminal outcome
        // releases the button.
        consumed = nfc_magic_app_is_working(instance);
    }

    return consumed;
}

void nfc_magic_scene_iso15693_write_on_exit(void* context) {
    NfcMagicApp* instance = context;

    iso15693_poller_stop(instance->iso15693_poller);
    iso15693_poller_free(instance->iso15693_poller);
    instance->iso15693_poller = NULL;
    nfc_magic_app_blink_stop(instance);
}
