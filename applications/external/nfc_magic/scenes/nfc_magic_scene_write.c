#include "../nfc_magic_app_i.h"

// The write, and the Write UID, of every card but an NfcV one. How it goes for each is in its plugin.

// Every block the dump holds is on the card. When the dump lacks some, those kept the card's old data,
// so say that instead of a plain success.
static void nfc_magic_scene_write_show_success(NfcMagicApp* instance) {
    if(instance->write_uid_mode) {
        nfc_magic_app_show_success(instance, NfcMagicSuccessWriteUid);
    } else if(nfc_magic_app_get_source_gaps(instance) == 0) {
        nfc_magic_app_show_success(instance, NfcMagicSuccessWrite);
    } else {
        nfc_magic_app_show_partial(instance, false);
    }
}

static void nfc_magic_scene_write_show_fail(NfcMagicApp* instance) {
    NfcMagicFailReason reason;
    if(instance->write_uid_mode) {
        // A card that was removed looks the same here as one that refused. Where the scan could not
        // tell whether the card is magic, both are likely.
        reason = (instance->protocol == NfcMagicProtocolClassic ||
                  instance->protocol == NfcMagicProtocolUscuidUlNotDetected) ?
                     NfcMagicFailReasonWriteUidMaybeNotMagic :
                     NfcMagicFailReasonWriteUid;
    } else {
        reason = instance->card_lost ? NfcMagicFailReasonWriteCardLost : NfcMagicFailReasonWrite;
    }
    nfc_magic_app_show_fail(instance, reason);
}

static void nfc_magic_scene_write_show_progress(NfcMagicApp* instance) {
    if(instance->write_uid_mode) {
        nfc_magic_app_show_progress(instance, "Writing the UID", NULL, false);
    } else {
        nfc_magic_app_show_progress(
            instance,
            "Writing",
            furi_string_get_cstr(instance->file_name),
            nfc_magic_app_is_source_in_pages(instance));
    }
}

void nfc_magic_scene_write_on_enter(void* context) {
    NfcMagicApp* instance = context;

    // The USCUID-UL poller tells its total itself, and a UID write has none
    const bool is_total_known = !instance->write_uid_mode &&
                                instance->protocol != NfcMagicProtocolUscuidUl &&
                                instance->protocol != NfcMagicProtocolUscuidUlNotDetected;
    instance->write_progress_total = is_total_known ? nfc_magic_app_get_source_size(instance) : 0;
    if(nfc_magic_app_is_source_in_pages(instance) && is_total_known) {
        // Of the gaps in a dump, a MIFARE Classic's are passed over and counted, while an Ultralight
        // write ends where they begin
        instance->write_progress_total -= nfc_magic_app_get_source_gaps(instance);
    }

    nfc_magic_app_show_card_search(instance, true);
    nfc_magic_app_start_job(instance, NfcMagicJobWrite);
}

bool nfc_magic_scene_write_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventCardDetected) {
            nfc_magic_scene_write_show_progress(instance);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            nfc_magic_scene_write_show_success(instance);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerPartial) {
            nfc_magic_app_show_partial(instance, false);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerAuthFail) {
            nfc_magic_app_show_fail(instance, NfcMagicFailReasonUnlock);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_scene_write_show_fail(instance);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        nfc_magic_app_update_progress(instance);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        // Back stops the write of a dump after the block it is at, so the card stays half written. A UID
        // write that has begun is finished first. Iso15693Write keeps Back until the write is over. This
        // scene doesn't, because for some of these cards it would be a trap: swallowing Back is only safe
        // where the write is guaranteed to report an outcome.
        //
        // gen1a and the USCUID-UL backdoor engine would be safe -- they run on raw nfc_start, so
        // PollerReady is a poll-cycle tick and their handlers reach Fail or Partial with no card -- and
        // are excluded only for want of testing.
        //
        // The rest are driven by an activation-Ready event. gen2/Classic and USCUID-direct report a
        // removed card once enough activations fail in a row, so there Back would only cost the wait.
        // gen4 never halts and fails its next write instead, but still ignores the Error event.
        if(instance->write_uid_mode) {
            // Straight back to the confirm screen: for MIFARE Classic the scene below is the dict
            // attack, which would start over and, with the card still there, come right back here.
            consumed = scene_manager_search_and_switch_to_previous_scene(
                instance->scene_manager, NfcMagicSceneWriteUidConfirm);
        } else if(nfc_magic_app_has_keys(instance)) {
            // The scene below can be the key search, which would start over and, with the card still
            // there, come right back here to write from block 0 again (#253).
            nfc_magic_app_switch_to_card_menu(instance);
            consumed = true;
        }
    }

    return consumed;
}

void nfc_magic_scene_write_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_stop_job(instance);
}
