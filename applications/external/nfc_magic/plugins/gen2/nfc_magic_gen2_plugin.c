#include "../../nfc_magic_app_i.h"
#include "../../magic/protocols/gen2/gen2_poller.h"

#include <flipper_application/flipper_application.h>

static NfcCommand nfc_magic_gen2_callback(Gen2PollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen2PollerEventTypeDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen2PollerEventTypeRequestMode) {
        event.data->poller_mode.mode = (instance->job == NfcMagicJobWipe) ? Gen2PollerModeWipe :
                                       instance->write_uid_mode ? Gen2PollerModeWriteUid :
                                                                  Gen2PollerModeWrite;
    } else if(event.type == Gen2PollerEventTypeRequestDataToWrite) {
        event.data->data_to_write.mfc_data =
            nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic);
    } else if(event.type == Gen2PollerEventTypeRequestTargetData) {
        event.data->target_data.mfc_data =
            nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
    } else if(event.type == Gen2PollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen2PollerEventTypePartial) {
        instance->write_failed_count = event.data->partial.failed_count;
        instance->card_lost = event.data->partial.card_lost;
        memcpy(
            instance->write_failed_bitmap,
            event.data->partial.failed_bitmap,
            sizeof(event.data->partial.failed_bitmap));
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerPartial);
        command = NfcCommandStop;
    } else if(event.type == Gen2PollerEventTypeFail) {
        instance->card_lost = event.data->fail.card_lost;
        instance->gen2_card_changed = event.data->fail.card_changed;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

static void nfc_magic_gen2_start(NfcMagicApp* instance) {
    instance->gen2_poller = gen2_poller_alloc(instance->nfc);
    if(instance->write_uid_mode) {
        gen2_poller_set_new_uid(instance->gen2_poller, instance->new_uid, instance->new_uid_len);
    }
    gen2_poller_start(instance->gen2_poller, nfc_magic_gen2_callback, instance);
}

static void nfc_magic_gen2_stop(NfcMagicApp* instance) {
    gen2_poller_stop(instance->gen2_poller);
    gen2_poller_free(instance->gen2_poller);
}

static uint16_t nfc_magic_gen2_get_progress(const NfcMagicApp* instance) {
    return gen2_poller_get_progress(instance->gen2_poller);
}

static const NfcMagicPluginScene nfc_magic_gen2_scenes[] = {
    NFC_MAGIC_PLUGIN_SCENE(gen2_menu, Gen2Menu),
    NFC_MAGIC_PLUGIN_SCENE(mf_classic_dict_attack, MfClassicDictAttack),
};

static const NfcMagicPlugin nfc_magic_gen2_plugin = {
    .scenes = nfc_magic_gen2_scenes,
    .scenes_count = COUNT_OF(nfc_magic_gen2_scenes),
    .start = nfc_magic_gen2_start,
    .stop = nfc_magic_gen2_stop,
    .get_progress = nfc_magic_gen2_get_progress,
};

NFC_MAGIC_PLUGIN_ENTRY(gen2)
