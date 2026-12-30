#include "../../nfc_magic_app_i.h"
#include "../../magic/protocols/uscuid_ul/uscuid_ul_poller.h"

#include <flipper_application/flipper_application.h>

static NfcCommand nfc_magic_uscuid_ul_callback(UscuidUlPollerEvent event, void* context) {
    NfcMagicApp* instance = context;
    furi_assert(event.data);

    NfcCommand command = NfcCommandContinue;

    if(event.type == UscuidUlPollerEventTypeDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventCardDetected);
    } else if(event.type == UscuidUlPollerEventTypeRequestMode) {
        if(instance->write_uid_mode) {
            event.data->poller_mode.mode = UscuidUlPollerModeWriteUid;
        } else if(instance->job == NfcMagicJobWipe) {
            event.data->poller_mode.mode = UscuidUlPollerModeWipe;
        } else {
            event.data->poller_mode.mode = UscuidUlPollerModeWrite;
        }
    } else if(event.type == UscuidUlPollerEventTypeRequestDataToWrite) {
        event.data->data_to_write.data =
            nfc_device_get_data(instance->source_dev, NfcProtocolMfUltralight);
    } else if(event.type == UscuidUlPollerEventTypeWriteProgress) {
        instance->write_progress_current = event.data->write_progress.pages_written;
        instance->write_progress_total = event.data->write_progress.pages_total;
    } else if(event.type == UscuidUlPollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
        command = NfcCommandStop;
    } else if(event.type == UscuidUlPollerEventTypePartial) {
        instance->write_failed_count = event.data->partial.failed_count;
        instance->card_lost = event.data->partial.card_lost;
        memcpy(
            instance->write_failed_bitmap,
            event.data->partial.failed_bitmap,
            sizeof(event.data->partial.failed_bitmap));
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerPartial);
        command = NfcCommandStop;
    } else if(event.type == UscuidUlPollerEventTypeFail) {
        instance->card_lost = event.data->fail.card_lost;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
        command = NfcCommandStop;
    } else if(event.type == UscuidUlPollerEventTypeAuthFailed) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerAuthFail);
        command = NfcCommandStop;
    }

    return command;
}

static void nfc_magic_uscuid_ul_start(NfcMagicApp* instance) {
    instance->uscuid_ul_poller = uscuid_ul_poller_alloc(instance->nfc);
    // Pick the write transport from detection: direct (CUID/ATS) vs backdoor wakeup.
    // A not-detected tag has zeroed data (wakeup None) -> the direct engine.
    uscuid_ul_poller_set_wakeup(instance->uscuid_ul_poller, instance->uscuid_ul_data.wakeup);
    if(instance->uscuid_ul_password_set) {
        // Authenticate before writes so protected pages on a genuine/ATS tag are writable.
        uscuid_ul_poller_set_password(instance->uscuid_ul_poller, instance->uscuid_ul_password);
    }
    if(instance->write_uid_mode) {
        uscuid_ul_poller_set_new_uid(instance->uscuid_ul_poller, instance->new_uid);
    }
    uscuid_ul_poller_start(instance->uscuid_ul_poller, nfc_magic_uscuid_ul_callback, instance);
}

static void nfc_magic_uscuid_ul_stop(NfcMagicApp* instance) {
    uscuid_ul_poller_stop(instance->uscuid_ul_poller);
    uscuid_ul_poller_free(instance->uscuid_ul_poller);
}

static const NfcMagicPluginScene nfc_magic_uscuid_ul_scenes[] = {
    NFC_MAGIC_PLUGIN_SCENE(uscuid_ul_menu, UscuidUlMenu),
    NFC_MAGIC_PLUGIN_SCENE(uscuid_ul_cfg, UscuidUlCfg),
    NFC_MAGIC_PLUGIN_SCENE(uscuid_ul_pwd_input, UscuidUlPwdInput),
    NFC_MAGIC_PLUGIN_SCENE(uscuid_ul_pwd_warn, UscuidUlPwdWarn),
};

static const NfcMagicPlugin nfc_magic_uscuid_ul_plugin = {
    .scenes = nfc_magic_uscuid_ul_scenes,
    .scenes_count = COUNT_OF(nfc_magic_uscuid_ul_scenes),
    .start = nfc_magic_uscuid_ul_start,
    .stop = nfc_magic_uscuid_ul_stop,
};

NFC_MAGIC_PLUGIN_ENTRY(uscuid_ul)
