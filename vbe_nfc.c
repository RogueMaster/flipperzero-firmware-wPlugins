#include "vbe_nfc.h"

#include <nfc/nfc_poller.h>
#include <nfc/protocols/mf_classic/mf_classic_poller.h>
#include <stdio.h>
#include <string.h>

struct VbeReader {
    Nfc* nfc;
    NfcPoller* poller;
    bool started;

    const MfClassicKey* keys;
    size_t key_count;
    size_t key_index;

    MfClassicData* start_data; // handed to the poller in RequestMode
    MfClassicData* result;

    VbeReadProgress progress;
    VbeReaderCallback callback;
    void* callback_context;
};

void vbe_uid_to_str(const MfClassicData* data, char* out, size_t out_size) {
    size_t len = 0;
    const uint8_t* uid = mf_classic_get_uid(data, &len);
    size_t n = 0;
    for(size_t i = 0; i < len && n + 2 < out_size; i++) {
        n += snprintf(out + n, out_size - n, "%02X", uid[i]);
    }
    if(out_size) out[n < out_size ? n : out_size - 1] = '\0';
}

static NfcCommand vbe_reader_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.protocol == NfcProtocolMfClassic);

    VbeReader* r = context;
    MfClassicPollerEvent* e = event.event_data;
    NfcCommand command = NfcCommandContinue;

    switch(e->type) {
    case MfClassicPollerEventTypeCardDetected:
        r->callback(r->callback_context, VbeReaderEventCardDetected, &r->progress);
        break;

    case MfClassicPollerEventTypeRequestMode: {
        // The poller has already identified the card: take its data (type, UID) and give it
        // back with no keys, so the dictionary attack starts from a clean slate.
        const MfClassicData* detected = nfc_poller_get_data(r->poller);
        mf_classic_copy(r->start_data, detected);
        r->start_data->key_a_mask = 0;
        r->start_data->key_b_mask = 0;
        memset(r->start_data->block_read_mask, 0, sizeof(r->start_data->block_read_mask));
        vbe_uid_to_str(r->start_data, r->progress.uid, sizeof(r->progress.uid));

        e->data->poller_mode.mode = MfClassicPollerModeDictAttackStandard;
        e->data->poller_mode.data = r->start_data;
        r->key_index = 0;

        if(r->start_data->type != MfClassicType1k) {
            r->callback(r->callback_context, VbeReaderEventWrongType, &r->progress);
            command = NfcCommandStop;
        } else {
            r->callback(r->callback_context, VbeReaderEventProgress, &r->progress);
        }
        break;
    }

    case MfClassicPollerEventTypeRequestKey:
        if(r->key_index < r->key_count) {
            e->data->key_request_data.key = r->keys[r->key_index++];
            e->data->key_request_data.key_provided = true;
        } else {
            e->data->key_request_data.key_provided = false;
        }
        break;

    case MfClassicPollerEventTypeNextSector:
        r->key_index = 0;
        r->progress.sector = e->data->next_sector_data.current_sector;
        r->callback(r->callback_context, VbeReaderEventProgress, &r->progress);
        break;

    case MfClassicPollerEventTypeKeyAttackStop:
        r->key_index = 0;
        break;

    case MfClassicPollerEventTypeDataUpdate:
        r->progress.keys_found = e->data->data_update.keys_found;
        r->progress.sector = e->data->data_update.current_sector;
        r->callback(r->callback_context, VbeReaderEventProgress, &r->progress);
        break;

    case MfClassicPollerEventTypeSuccess:
        mf_classic_copy(r->result, nfc_poller_get_data(r->poller));
        r->callback(r->callback_context, VbeReaderEventDone, &r->progress);
        command = NfcCommandStop;
        break;

    case MfClassicPollerEventTypeCardLost:
        // The poller keeps the UID of the first card only, so a card put back later cannot be
        // checked against it. Stop instead of risking a mix of two cards.
        r->callback(r->callback_context, VbeReaderEventCardLost, &r->progress);
        command = NfcCommandStop;
        break;

    case MfClassicPollerEventTypeFail:
        r->callback(r->callback_context, VbeReaderEventFailed, &r->progress);
        command = NfcCommandStop;
        break;

    default:
        break;
    }

    return command;
}

VbeReader* vbe_reader_alloc(
    const MfClassicKey* keys,
    size_t key_count,
    VbeReaderCallback callback,
    void* context) {
    furi_assert(callback);
    VbeReader* r = malloc(sizeof(VbeReader));
    r->keys = keys;
    r->key_count = key_count;
    r->callback = callback;
    r->callback_context = context;
    r->start_data = mf_classic_alloc();
    r->result = mf_classic_alloc();
    r->nfc = nfc_alloc();
    r->poller = NULL;
    r->started = false;
    return r;
}

void vbe_reader_start(VbeReader* r) {
    furi_assert(r);
    furi_assert(!r->started);
    r->poller = nfc_poller_alloc(r->nfc, NfcProtocolMfClassic);
    nfc_poller_start(r->poller, vbe_reader_poller_callback, r);
    r->started = true;
}

void vbe_reader_stop(VbeReader* r) {
    furi_assert(r);
    if(!r->started) return;
    nfc_poller_stop(r->poller);
    nfc_poller_free(r->poller);
    r->poller = NULL;
    r->started = false;
}

void vbe_reader_free(VbeReader* r) {
    furi_assert(r);
    vbe_reader_stop(r);
    nfc_free(r->nfc);
    mf_classic_free(r->start_data);
    mf_classic_free(r->result);
    free(r);
}

const MfClassicData* vbe_reader_get_data(const VbeReader* r) {
    furi_assert(r);
    return r->result;
}
