#include "nfc_tag.h"
#include "tle.h"

#include <furi.h>
#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_scanner.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller.h>

#include <string.h>

struct NfcTagReader {
    Nfc* nfc;
    NfcScanner* scanner;
    NfcPoller* poller;
    NfcTagCallback callback;
    void* context;
    uint8_t bytes[768];
    size_t byte_count;
    bool scanning;
    bool polling;
};

static void scanner_callback(NfcScannerEvent event, void* context) {
    NfcTagReader* reader = context;
    if(event.type != NfcScannerEventTypeDetected) return;
    for(size_t i = 0; i < event.data.protocol_num; i++) {
        if(event.data.protocols[i] == NfcProtocolMfUltralight) {
            reader->callback(NfcTagEventDetected, reader->context);
            return;
        }
    }
}

static NfcCommand poller_callback(NfcGenericEvent event, void* context) {
    NfcTagReader* reader = context;
    if(event.protocol != NfcProtocolMfUltralight) return NfcCommandContinue;

    const MfUltralightPollerEvent* mfu_event = event.event_data;
    if(mfu_event->type == MfUltralightPollerEventTypeAuthRequest) {
        mfu_event->data->auth_context.skip_auth = true;
        return NfcCommandContinue;
    }
    if(mfu_event->type == MfUltralightPollerEventTypeReadSuccess) {
        const MfUltralightData* data = nfc_poller_get_data(reader->poller);
        reader->byte_count = 0;
        if(data && data->pages_read > 4) {
            uint16_t last = data->pages_read;
            if(last > 130) last = 130;
            for(uint16_t page = 4; page < last; page++) {
                for(uint8_t b = 0; b < MF_ULTRALIGHT_PAGE_SIZE; b++) {
                    if(reader->byte_count < sizeof(reader->bytes)) {
                        reader->bytes[reader->byte_count++] = data->page[page].data[b];
                    }
                }
            }
        }
        reader->callback(NfcTagEventReadOk, reader->context);
        return NfcCommandStop;
    }
    if(mfu_event->type == MfUltralightPollerEventTypeReadFailed) {
        reader->callback(NfcTagEventReadFail, reader->context);
        return NfcCommandStop;
    }
    return NfcCommandContinue;
}

NfcTagReader* nfc_tag_reader_alloc(NfcTagCallback callback, void* context) {
    NfcTagReader* reader = malloc(sizeof(NfcTagReader));
    memset(reader, 0, sizeof(NfcTagReader));
    reader->nfc = nfc_alloc();
    reader->scanner = nfc_scanner_alloc(reader->nfc);
    reader->callback = callback;
    reader->context = context;
    return reader;
}

void nfc_tag_reader_stop(NfcTagReader* reader) {
    if(reader->scanning) {
        nfc_scanner_stop(reader->scanner);
        reader->scanning = false;
    }
    if(reader->polling) {
        nfc_poller_stop(reader->poller);
        nfc_poller_free(reader->poller);
        reader->poller = NULL;
        reader->polling = false;
    }
}

void nfc_tag_reader_free(NfcTagReader* reader) {
    nfc_tag_reader_stop(reader);
    nfc_scanner_free(reader->scanner);
    nfc_free(reader->nfc);
    free(reader);
}

void nfc_tag_reader_start_scan(NfcTagReader* reader) {
    nfc_tag_reader_stop(reader);
    reader->byte_count = 0;
    nfc_scanner_start(reader->scanner, scanner_callback, reader);
    reader->scanning = true;
}

void nfc_tag_reader_start_read(NfcTagReader* reader) {
    if(reader->scanning) {
        nfc_scanner_stop(reader->scanner);
        reader->scanning = false;
    }
    if(reader->polling) return;
    reader->poller = nfc_poller_alloc(reader->nfc, NfcProtocolMfUltralight);
    nfc_poller_start(reader->poller, poller_callback, reader);
    reader->polling = true;
}

bool nfc_tag_reader_copy_text(NfcTagReader* reader, char* text, size_t text_len) {
    return tle_extract_from_bytes(reader->bytes, reader->byte_count, text, text_len);
}
