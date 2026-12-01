// D-STAR transmitter: headers, frames and ends in (from the host), bits out (to the radio).
//
// The host side queues items in order: a header, 12-byte frames, an end. The
// radio side pulls the air bit stream of the transmission at the head of the
// queue: bit-sync preamble, frame sync, the coded header, frames, then the end
// pattern. Items for the next transmission can queue up behind the current
// one. If the host falls behind, silence frames fill the gap (with the resync
// in every 21st slot).
//
// Single producer (host thread) and single consumer (radio interrupt; begin()
// runs on the host thread between transmissions). The consumer never blocks.
#pragma once

#include "dstar.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DSTAR_TX_QUEUE    80u // items (64 frames = 1.28 s plus headers/ends)
#define DSTAR_TX_MAX_FILL 50u // silence frames in a row before giving up (1 s)

typedef enum {
    DStarTxIdle,
    DStarTxPreamble,
    DStarTxSync,
    DStarTxHeader,
    DStarTxFrames,
    DStarTxEnd,
    DStarTxTail,
    DStarTxDone,
} DStarTxState;

typedef enum {
    DStarItemHeader,
    DStarItemFrame,
    DStarItemEnd,
} DStarItemType;

typedef struct {
    uint8_t type;
    uint8_t data[DSTAR_HEADER_LEN];
} DStarTxItem;

typedef struct {
    DStarTxItem q[DSTAR_TX_QUEUE];
    volatile uint32_t head; // items written (host)
    volatile uint32_t tail; // items read (radio)
    // radio side
    volatile DStarTxState state;
    uint8_t header_bits[DSTAR_HEADER_CODED];
    unsigned preamble_bits;
    unsigned pos; // bit position inside the current segment
    uint8_t frame[DSTAR_FRAME_LEN]; // the frame being sent
    unsigned slot;
    unsigned fill_run; // silence frames in a row
    unsigned fill_debt; // silence frames sent in place of host frames that then arrived late
    bool last; // the frame being sent is the last: the end pattern replaces its slow data
    // level/duration conversion
    uint8_t invert;
    uint64_t bit_index; // bits sent since the start
    int pending; // look-ahead bit, -1 = none
    // stats
    uint32_t frames_sent;
    uint32_t fill_frames;
    uint32_t late_dropped; // host frames skipped to get back in step after an underrun
    uint32_t transmissions;
    uint32_t dropped; // items refused because the queue was full or no header opened them
    bool open; // host side: a header was queued and its end not yet
} DStarTx;

void dstar_tx_init(DStarTx* tx);
void dstar_tx_set_preamble_ms(DStarTx* tx, unsigned ms);

// Host side.
bool dstar_tx_push_header(DStarTx* tx, const uint8_t header[DSTAR_HEADER_LEN]);
bool dstar_tx_push_frame(DStarTx* tx, const uint8_t frame[DSTAR_FRAME_LEN]);
void dstar_tx_push_eot(DStarTx* tx);
unsigned dstar_tx_space(const DStarTx* tx); // free items
unsigned dstar_tx_queued(const DStarTx* tx); // items waiting
// A header is waiting at the head of the queue (a transmission to start).
bool dstar_tx_pending(const DStarTx* tx);
// True when a transmission is waiting and enough of it is buffered to key up
// (its header plus `prebuffer` frames, or its end).
bool dstar_tx_ready(const DStarTx* tx, unsigned prebuffer);
static inline bool dstar_tx_active(const DStarTx* tx) {
    return tx->state != DStarTxIdle && tx->state != DStarTxDone;
}
// Forget everything queued (e.g. TX was disarmed).
void dstar_tx_abort(DStarTx* tx);
// Between transmissions: drop leftovers of a finished one (late frames or an
// end that arrived after a host-went-away ending) so a waiting header can
// reach the head of the queue. Call on the consumer side while idle.
void dstar_tx_drop_stale(DStarTx* tx);

// Radio side: start the transmission at the head of the queue (call on the
// host thread when dstar_tx_ready()); false if there is none.
bool dstar_tx_begin(DStarTx* tx);
// Next air bit; returns false once the transmission is over.
bool dstar_tx_next_bit(DStarTx* tx, uint8_t* bit);
// Next run of equal bits as (level, duration in us), timed from the
// transmission's start so the bit rate never drifts. Returns false at the end.
bool dstar_tx_next_run(DStarTx* tx, bool* level, uint32_t* duration_us);

// A frame of AMBE silence for slot `index` of a transmission, carrying a
// 20-character slow-data text message (or filler if msg is NULL).
void dstar_build_message_frame(uint8_t frame[DSTAR_FRAME_LEN], unsigned index, const char* msg);

#ifdef __cplusplus
}
#endif
