#pragma once

#include <furi.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

/** Writes the queued blocks to the card on a worker thread (the _sync_ calls block).
 *
 *  - Waits for a card and checks its UID against the one that was read; nothing is written on
 *    a different card.
 *  - For every queued block: reads it first. If it already holds the target it is only counted
 *    (so a retry after an interruption can never apply an INC/DEC twice); otherwise it picks
 *    INC/DEC/WR from what the card holds now, writes, reads back and compares all 16 bytes.
 *  - Never writes a sector trailer or block 0. */

typedef enum {
    VbeWriterEventCardFound, // UID matches, writing begins
    VbeWriterEventProgress, // status->index / total / label / verifying
    VbeWriterEventDone,
    VbeWriterEventWrongCard, // status->text = got UID (also when the card is swapped mid-write)
    VbeWriterEventCardLost, // status->index blocks done
    VbeWriterEventFailed, // status->text = reason
} VbeWriterEvent;

typedef struct {
    uint8_t index; // 1-based block being handled, or blocks done on CardLost/Done
    uint8_t total;
    bool verifying;
    char label[32]; // "S1B1 2000>2100 INC"
    char text[48];
} VbeWriteStatus;

/** Called from the worker thread. Do not block. */
typedef void (*VbeWriterCallback)(void* context, VbeWriterEvent event, const VbeWriteStatus* s);

typedef struct VbeWriter VbeWriter;

/** Copies everything it needs, so the caller's data may change afterwards. */
VbeWriter* vbe_writer_alloc(
    const MfClassicData* orig,
    const MfClassicBlock* pend,
    uint64_t pend_mask,
    VbeWriterCallback callback,
    void* context);

void vbe_writer_start(VbeWriter* writer);

/** Asks the thread to stop and waits for it. Safe to call twice. */
void vbe_writer_stop(VbeWriter* writer);

/** Bit i is set for every block the card is known to hold with its target value (written and
 *  verified, or already there). Read it after vbe_writer_stop(). */
uint64_t vbe_writer_done_mask(const VbeWriter* writer);

/** What the worker last saw on the card, for blocks that are not done. Read after
 *  vbe_writer_stop(). `seen_mask` bit i: block i was read (`seen[i]` holds what the card had).
 *  `uncertain_mask` bit i: a write to block i was attempted and nothing was read after it, so
 *  the card may already hold the new value even though `seen[i]` says otherwise. */
uint64_t vbe_writer_seen_mask(const VbeWriter* writer);
const MfClassicBlock* vbe_writer_seen(const VbeWriter* writer);
uint64_t vbe_writer_uncertain_mask(const VbeWriter* writer);

void vbe_writer_free(VbeWriter* writer);
