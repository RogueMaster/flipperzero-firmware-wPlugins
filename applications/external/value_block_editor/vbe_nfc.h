#pragma once

#include <furi.h>
#include <nfc/nfc.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

/** Reads a MIFARE Classic 1K card with a fixed list of keys, using the firmware's asynchronous
 *  dictionary-attack poller. The system dictionary is never used: a sector whose key is not in
 *  the list stays unread. */

typedef enum {
    VbeReaderEventCardDetected,
    VbeReaderEventProgress,
    VbeReaderEventDone, // vbe_reader_get_data() is valid
    VbeReaderEventFailed,
    VbeReaderEventCardLost, // card left the field; the reader has stopped
    VbeReaderEventWrongType, // not a 1K card
} VbeReaderEvent;

typedef struct {
    char uid[21]; // hex, empty until the card is identified
    uint8_t sector; // sector being worked on, 0..15
    uint8_t keys_found; // 0..32
} VbeReadProgress;

/** Called from the poller thread. Do not block; hand work over with custom events. */
typedef void (*VbeReaderCallback)(void* context, VbeReaderEvent event, const VbeReadProgress* p);

typedef struct VbeReader VbeReader;

/** `keys` must stay valid until vbe_reader_free(). */
VbeReader* vbe_reader_alloc(
    const MfClassicKey* keys,
    size_t key_count,
    VbeReaderCallback callback,
    void* context);

/** Starts waiting for a card. */
void vbe_reader_start(VbeReader* reader);

/** Stops the poller (blocks until it has stopped). Safe to call twice. */
void vbe_reader_stop(VbeReader* reader);

void vbe_reader_free(VbeReader* reader);

/** Card data after VbeReaderEventDone. */
const MfClassicData* vbe_reader_get_data(const VbeReader* reader);

/** Upper-case hex UID of `data`. */
void vbe_uid_to_str(const MfClassicData* data, char* out, size_t out_size);
