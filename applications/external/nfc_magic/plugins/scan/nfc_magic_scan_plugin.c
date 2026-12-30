#include "../../nfc_magic_app_i.h"
#include "../../magic/nfc_magic_scanner.h"

#include <flipper_application/flipper_application.h>

static void nfc_magic_scan_callback(NfcMagicScannerEvent event, void* context) {
    furi_assert(context);

    NfcMagicApp* instance = context;

    if(event.type == NfcMagicScannerEventTypeDetected) {
        instance->protocol = event.data.protocol;
        instance->gen2_type = event.data.gen2_type;
        instance->gen1_uid_len = event.data.gen1_uid_len;
        instance->uscuid_ul_data = event.data.uscuid_ul;
        instance->iso15693_card = event.data.iso15693;
        memcpy(instance->card_uid, event.data.uid, sizeof(instance->card_uid));
        instance->card_uid_len = event.data.uid_len;
        if(instance->protocol == NfcMagicProtocolGen4) {
            gen4_copy(instance->gen4_data, nfc_magic_scanner_get_gen4_data(instance->scanner));
        }
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerSuccess);
    } else if(event.type == NfcMagicScannerEventTypeDetectedNotMagic) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventWorkerFail);
    }
}

static void nfc_magic_scan_start(NfcMagicApp* instance) {
    instance->scanner = nfc_magic_scanner_alloc(instance->nfc, instance->storage);
    nfc_magic_scanner_set_gen4_password(instance->scanner, instance->gen4_password);
    nfc_magic_scanner_start(instance->scanner, nfc_magic_scan_callback, instance);
}

static void nfc_magic_scan_stop(NfcMagicApp* instance) {
    nfc_magic_scanner_stop(instance->scanner);
    nfc_magic_scanner_free(instance->scanner);
}

static const NfcMagicPlugin nfc_magic_scan_plugin = {
    .start = nfc_magic_scan_start,
    .stop = nfc_magic_scan_stop,
};

NFC_MAGIC_PLUGIN_ENTRY(scan)
