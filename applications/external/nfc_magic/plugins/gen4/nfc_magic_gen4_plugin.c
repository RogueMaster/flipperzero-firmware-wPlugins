#include "nfc_magic_gen4_plugin.h"
#include "../../magic/protocols/gen4/gen4_poller.h"

#include <flipper_application/flipper_application.h>

static NfcCommand nfc_magic_gen4_callback(Gen4PollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == Gen4PollerEventTypeCardDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == Gen4PollerEventTypeRequestMode) {
        event.data->request_mode.mode = (instance->job == NfcMagicJobWipe) ? Gen4PollerModeWipe :
                                        instance->write_uid_mode ? Gen4PollerModeWriteUid :
                                                                   Gen4PollerModeWrite;
    } else if(event.type == Gen4PollerEventTypeRequestDataToWrite) {
        const NfcProtocol protocol = nfc_device_get_protocol(instance->source_dev);
        event.data->request_data.protocol = protocol;
        event.data->request_data.data = nfc_device_get_data(instance->source_dev, protocol);
    } else if(event.type == Gen4PollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == Gen4PollerEventTypeFail) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    }

    return command;
}

static void nfc_magic_gen4_start(NfcMagicApp* instance) {
    instance->gen4_poller = gen4_poller_alloc(instance->nfc);
    gen4_poller_set_password(instance->gen4_poller, instance->gen4_password);
    if(instance->write_uid_mode) {
        gen4_poller_set_new_uid(instance->gen4_poller, instance->new_uid, instance->new_uid_len);
    }
    gen4_poller_start(instance->gen4_poller, nfc_magic_gen4_callback, instance);
}

void nfc_magic_gen4_stop(NfcMagicApp* instance) {
    furi_assert(instance);

    gen4_poller_stop(instance->gen4_poller);
    gen4_poller_update_config(instance->gen4_poller, &instance->gen4_data->config);
    instance->gen4_password = gen4_poller_get_password(instance->gen4_poller);
    gen4_poller_free(instance->gen4_poller);
}

static uint16_t nfc_magic_gen4_get_progress(const NfcMagicApp* instance) {
    return gen4_poller_get_progress(instance->gen4_poller);
}

static const NfcMagicPluginScene nfc_magic_gen4_scenes[] = {
    NFC_MAGIC_PLUGIN_SCENE(gen4_menu, Gen4Menu),
    NFC_MAGIC_PLUGIN_SCENE(gen4_confirm, Gen4Confirm),
    NFC_MAGIC_PLUGIN_SCENE(gen4_run, Gen4Run),
    NFC_MAGIC_PLUGIN_SCENE(gen4_show_cfg, Gen4ShowCfg),
    NFC_MAGIC_PLUGIN_SCENE(gen4_show_info, Gen4ShowInfo),
    NFC_MAGIC_PLUGIN_SCENE(gen4_select_shd_mode, Gen4SelectShdMode),
};

static const NfcMagicPlugin nfc_magic_gen4_plugin = {
    .scenes = nfc_magic_gen4_scenes,
    .scenes_count = COUNT_OF(nfc_magic_gen4_scenes),
    .start = nfc_magic_gen4_start,
    .stop = nfc_magic_gen4_stop,
    .get_progress = nfc_magic_gen4_get_progress,
};

NFC_MAGIC_PLUGIN_ENTRY(gen4)
