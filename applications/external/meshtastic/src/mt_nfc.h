// NFC: reads the tag held to the Flipper (an NTAG or MIFARE Ultralight, the kind
// Meshtastic links are written on), writes one, or is one.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>

typedef struct MtNfc MtNfc;

// A tag was read: its data area (from page 4 on), where an NDEF message is. Return true
// when it had what was wanted: reading then stops until the next mt_nfc_start. Called on
// the reader's thread.
typedef bool (*MtNfcCallback)(void* context, const uint8_t* data, size_t size);

MtNfc* mt_nfc_alloc(void);
void mt_nfc_free(MtNfc* nfc);
void mt_nfc_set_callback(MtNfc* nfc, MtNfcCallback callback, void* context);

// Starts looking for a tag: the NFC field is on from here to mt_nfc_stop.
void mt_nfc_start(MtNfc* nfc);
void mt_nfc_stop(MtNfc* nfc);

// The most of a tag's data area a read gives: an NTAG216's (222 pages from page 4).
#define MT_NFC_READ_MAX 888

// One look for a tag, for up to `ms`, on the calling thread: copies its data area (from page
// 4 on) to buf and returns its length, or 0 when none was read. Returns early, with
// *stopped set, when the thread gets `stop_flag`.
size_t mt_nfc_read_once(uint8_t* buf, size_t size, uint32_t ms, uint32_t stop_flag, bool* stopped);

// The other way round: the Flipper is a tag (an NTAG215) for a phone to read.
typedef struct MtNfcTag MtNfcTag;

// Starts being a tag whose NDEF data area (from page 4 on) is `data`, with a UID made
// from `id`. NULL when the data does not fit. A reader can not change it.
MtNfcTag* mt_nfc_tag_start(const uint8_t* data, size_t size, uint32_t id);
void mt_nfc_tag_stop(MtNfcTag* tag);

// Writing a tag: puts an NDEF message on the NTAG or MIFARE Ultralight held to the Flipper.
typedef struct MtNfcWriter MtNfcWriter;

typedef enum {
    MtNfcWriteTagReady, // a tag that can take the data is there: mt_nfc_writer_go writes it
    MtNfcWriteTagUnusable, // not formatted for NDEF, locked, or too small
    MtNfcWriteDone, // written and read back; nothing more happens until the writer is stopped
    MtNfcWriteFailed, // the tag moved away, or did not read back the same; it looks again
} MtNfcWriteEvent;

// Called on the writer's thread.
typedef void (*MtNfcWriteCallback)(void* context, MtNfcWriteEvent event);

// Starts looking for a tag to hold `data` (the tag's data area from page 4 on, as
// mt_contact_tag_data makes it). Nothing is written before mt_nfc_writer_go.
MtNfcWriter* mt_nfc_writer_start(
    const uint8_t* data,
    size_t size,
    MtNfcWriteCallback callback,
    void* context);
// Writes to the tag that was reported ready.
void mt_nfc_writer_go(MtNfcWriter* writer);
void mt_nfc_writer_stop(MtNfcWriter* writer);
