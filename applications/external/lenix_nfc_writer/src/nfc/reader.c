// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "reader.h"
#include "trial_radio.h"
#include <furi.h>
#include "lock_read.h"
#include <stdlib.h>
#include <string.h>

enum {
    ReaderDone = 1,
    ScanTimeoutMs = 15000
};

struct TagReader {
    BitBuffer* tx;
    BitBuffer* rx;
    Nfc* nfc;
    NfcPoller* poller;
    FuriEventFlag* flags;
    uint32_t started;
    ReadResult result;
    TagReading pending;
    bool strict;
    TrialScan scan;
    BlockTrial* trial;
    TrialConsent consent;
};

static ReadResult read_ready(TagReader* reader, Iso15693_3Poller* iso) {
    const Iso15693_3Data* data = nfc_poller_get_data(reader->poller);
    if(!data) return ReadCommunicationError;

    TagReading* tag = &reader->pending;
    size_t length = 0;
    const uint8_t* uid = iso15693_3_get_uid(data, &length);
    if(!uid || length != sizeof(tag->uid)) return ReadCommunicationError;
    if(!matches_slix_l(uid)) return ReadUnsupported;
    memcpy(tag->uid, uid, length);

    tag->block_count = iso15693_3_get_block_count(data);
    tag->block_size = iso15693_3_get_block_size(data);
    if(!(data->system_info.flags & ISO15693_3_SYSINFO_FLAG_MEMORY) ||
       tag->block_count != BlockCount || tag->block_size != BlockSize) {
        return ReadGeometryError;
    }

    if(reader->strict) {
        TrialRadio radio = {.iso = iso, .tx = reader->tx, .rx = reader->rx, .target = *tag};
        if(reader->trial) {
            // A new activation follows the confirmation dialog. Reject another UID
            // before querying even an otherwise identical, fully unlocked chip.
            if(reader->trial->state != TrialPrepared) return ReadCommunicationError;
            if(memcmp(tag->uid, reader->consent.uid, sizeof(tag->uid)) ||
               memcmp(tag->uid, reader->trial->original.tag.uid, sizeof(tag->uid))) {
                reader->trial->state = TrialStopped;
                return ReadTagChanged;
            }
            radio_confirm(&radio, reader->trial, &reader->consent);
            return ReadComplete;
        }
        if(!radio_inspect(&radio, &reader->scan)) return ReadCommunicationError;
        *tag = reader->scan.tag;
        return ReadComplete;
    }

    // Ready can also mean that an optional command timed out during activation.
    Payload* payload = &tag->payload;
    uint32_t data_start = furi_get_tick();
    Iso15693_3Error blocks =
        iso15693_3_poller_read_blocks(iso, payload->bytes, BlockCount, BlockSize);
    FURI_LOG_D(
        "NFCW",
        "Ready data ticks=%u sdk=Iso15693_3Error%s(%u) scan_ticks=%u",
        (unsigned)(furi_get_tick() - data_start),
        lock_error_name(blocks),
        (unsigned)blocks,
        (unsigned)(furi_get_tick() - reader->started));
    if(blocks != Iso15693_3ErrorNone) return ReadBlockError;
    read_lock_bits(iso, reader->tx, reader->rx, tag);

    uint8_t final_uid[ISO15693_3_UID_SIZE];
    Iso15693_3Error inventory = iso15693_3_poller_inventory(iso, final_uid);
    FURI_LOG_D(
        "NFCW",
        "Final inventory sdk=Iso15693_3Error%s(%u) scan_ticks=%u",
        lock_error_name(inventory),
        (unsigned)inventory,
        (unsigned)(furi_get_tick() - reader->started));
    if(inventory != Iso15693_3ErrorNone) {
        return ReadCommunicationError;
    }
    if(memcmp(tag->uid, final_uid, sizeof(final_uid))) return ReadTagChanged;
    return ReadComplete;
}

static NfcCommand on_event(NfcGenericEvent event, void* context) {
    TagReader* reader = context;
    if(furi_event_flag_get(reader->flags) & ReaderDone) return NfcCommandStop;
    const Iso15693_3PollerEvent* response = event.event_data;
    if(event.protocol != NfcProtocolIso15693_3 || !response || !event.instance) {
        reader->result = ReadCommunicationError;
    } else if(response->type == Iso15693_3PollerEventTypeReady) {
        reader->result = read_ready(reader, event.instance);
    } else {
        if(response->data) {
            FURI_LOG_D(
                "NFCW",
                "Activation sdk=Iso15693_3Error%s(%u) scan_ticks=%u",
                lock_error_name(response->data->error),
                (unsigned)response->data->error,
                (unsigned)(furi_get_tick() - reader->started));
        }
        if(!reader->strict && response->data &&
           (response->data->error == Iso15693_3ErrorTimeout ||
            response->data->error == Iso15693_3ErrorNotPresent)) {
            return NfcCommandContinue;
        }
        reader->result = ReadCommunicationError;
    }

    if(reader->trial && reader->trial->state == TrialPrepared) reader->trial->state = TrialStopped;
    // Publish only after the last write. The UI owns shutdown and all dialogs.
    furi_event_flag_set(reader->flags, ReaderDone);
    return NfcCommandStop;
}

static TagReader* create_reader(bool strict) {
    TagReader* reader = malloc(sizeof(TagReader));
    *reader = (TagReader){0};
    reader->strict = strict;
    reader->flags = furi_event_flag_alloc();
    reader->tx = bit_buffer_alloc(16);
    reader->rx = bit_buffer_alloc(64);
    reader->nfc = nfc_alloc();
    reader->poller = nfc_poller_alloc(reader->nfc, NfcProtocolIso15693_3);
    reader->started = furi_get_tick();
    return reader;
}

TagReader* reader_start(void) {
    TagReader* reader = create_reader(false);
    nfc_poller_start(reader->poller, on_event, reader);
    return reader;
}

TagReader* reader_preflight(void) {
    TagReader* reader = create_reader(true);
    nfc_poller_start(reader->poller, on_event, reader);
    return reader;
}

bool reader_snapshot(TagReader* reader, TrialScan* output) {
    if(!(furi_event_flag_get(reader->flags) & ReaderDone) || !reader->scan.complete_without_retry)
        return false;
    *output = reader->scan;
    return true;
}

TagReader* reader_attempt(BlockTrial* trial, const TrialConsent* consent) {
    TagReader* reader = create_reader(true);
    reader->trial = trial;
    reader->consent = *consent;
    nfc_poller_start(reader->poller, on_event, reader);
    return reader;
}

ReadResult reader_poll(TagReader* reader, TagReading* output) {
    if(furi_event_flag_get(reader->flags) & ReaderDone) {
        if(reader->result == ReadComplete) *output = reader->pending;
        return reader->result;
    }
    // A confirmed transaction terminates with the first event. Never discard an in-flight result.
    if(reader->trial) return ReadWaiting;
    if(furi_get_tick() - reader->started >= furi_ms_to_ticks(ScanTimeoutMs)) return ReadTimeout;
    return ReadWaiting;
}

void reader_free(TagReader* reader) {
    nfc_poller_stop(reader->poller);
    nfc_poller_free(reader->poller);
    nfc_free(reader->nfc);
    bit_buffer_free(reader->rx);
    bit_buffer_free(reader->tx);
    furi_event_flag_free(reader->flags);
    free(reader);
}
