#include "../../nfc_magic_app_i.h"
#include "../../magic/protocols/gen1a/gen1a_poller.h"

#include <flipper_application/flipper_application.h>

static Gen1aPollerMode nfc_magic_gen1_get_mode(const NfcMagicApp* instance) {
    switch(instance->job) {
    case NfcMagicJobWipe:
        return Gen1aPollerModeWipe;
    case NfcMagicJobDump:
        return Gen1aPollerModeDump;
    default:
        return instance->write_uid_mode ? Gen1aPollerModeWriteUid : Gen1aPollerModeWrite;
    }
}

static NfcCommand nfc_magic_gen1_callback(Gen1aPollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen1aPollerEventTypeDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen1aPollerEventTypeRequestMode) {
        event.data->request_mode.mode = nfc_magic_gen1_get_mode(instance);
    } else if(event.type == Gen1aPollerEventTypeRequestDataToWrite) {
        event.data->data_to_write.mfc_data =
            nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic);
    } else if(event.type == Gen1aPollerEventTypeRequestDataToDump) {
        event.data->data_to_dump.mfc_data = instance->dump_data;
    } else if(event.type == Gen1aPollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen1aPollerEventTypeFail) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

static void nfc_magic_gen1_start(NfcMagicApp* instance) {
    instance->gen1a_poller = gen1a_poller_alloc(instance->nfc);
    if(instance->job != NfcMagicJobWrite) {
        gen1a_poller_set_uid_len(instance->gen1a_poller, instance->gen1_uid_len);
    } else if(instance->write_uid_mode) {
        gen1a_poller_set_new_uid(
            instance->gen1a_poller, instance->card_uid, instance->new_uid, instance->new_uid_len);
    }
    gen1a_poller_start(instance->gen1a_poller, nfc_magic_gen1_callback, instance);
}

static void nfc_magic_gen1_stop(NfcMagicApp* instance) {
    gen1a_poller_stop(instance->gen1a_poller);
    gen1a_poller_free(instance->gen1a_poller);
}

static uint16_t nfc_magic_gen1_get_progress(const NfcMagicApp* instance) {
    return gen1a_poller_get_progress(instance->gen1a_poller);
}

static const NfcMagicPluginScene nfc_magic_gen1_scenes[] = {
    NFC_MAGIC_PLUGIN_SCENE(gen1_menu, Gen1Menu),
    NFC_MAGIC_PLUGIN_SCENE(dump, Dump),
    NFC_MAGIC_PLUGIN_SCENE(gen1_save_name, Gen1SaveName),
};

static const NfcMagicPlugin nfc_magic_gen1_plugin = {
    .scenes = nfc_magic_gen1_scenes,
    .scenes_count = COUNT_OF(nfc_magic_gen1_scenes),
    .start = nfc_magic_gen1_start,
    .stop = nfc_magic_gen1_stop,
    .get_progress = nfc_magic_gen1_get_progress,
};

NFC_MAGIC_PLUGIN_ENTRY(gen1)
