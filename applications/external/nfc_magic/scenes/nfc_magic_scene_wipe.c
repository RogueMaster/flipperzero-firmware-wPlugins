#include "../nfc_magic_app_i.h"

// The wipe of every card but an NfcV one. How it goes for each is in its plugin.

void nfc_magic_scene_wipe_on_enter(void* context) {
    NfcMagicApp* instance = context;

    if(nfc_magic_app_has_keys(instance)) {
        const MfClassicData* target =
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
        instance->write_progress_total = mf_classic_get_total_block_num(target->type);
    } else if(instance->protocol == NfcMagicProtocolGen4) {
        instance->write_progress_total = GEN4_POLLER_BLOCKS_TOTAL;
    } else if(instance->protocol == NfcMagicProtocolUscuidUl) {
        instance->write_progress_total = 0; // its poller tells
    } else { // Gen 1
        instance->write_progress_total = mf_classic_get_total_block_num(MfClassicType1k);
    }

    nfc_magic_app_show_card_search(instance, true);
    nfc_magic_app_start_job(instance, NfcMagicJobWipe);
}

bool nfc_magic_scene_wipe_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventCardDetected) {
            nfc_magic_app_show_progress(
                instance,
                "Wiping",
                nfc_magic_app_get_card_name(instance),
                instance->protocol == NfcMagicProtocolUscuidUl);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerSuccess) {
            nfc_magic_app_show_success(instance, NfcMagicSuccessWipe);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerPartial) {
            nfc_magic_app_show_partial(instance, true);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerAuthFail) {
            nfc_magic_app_show_fail(instance, NfcMagicFailReasonUnlock);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventWorkerFail) {
            nfc_magic_app_show_fail(
                instance,
                instance->card_lost ? NfcMagicFailReasonWipeCardLost : NfcMagicFailReasonWipe);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        nfc_magic_app_update_progress(instance);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_card_menu(instance);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_wipe_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_magic_app_stop_job(instance);
}
