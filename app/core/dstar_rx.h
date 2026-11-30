// D-STAR receiver: hard bits in, MMDVM-style events out.
//
// Feed it one demodulated bit at a time (already clock-recovered). It hunts
// for the frame sync (or, joining late, two resyncs 21 frames apart) in both
// polarities, decodes the header, then hands out 12-byte voice frames until the
// end pattern or until the resyncs stop.
#pragma once

#include "dstar.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DStarRxHeader, // data = 41 header bytes, CRC good
    DStarRxHeaderBad, // data = 41 bytes whose CRC failed (for display/stats only)
    DStarRxData, // data = 12 bytes as on air (AMBE, then slow data still scrambled)
    DStarRxLost, // the stream stopped without an end pattern
    DStarRxEnd, // end pattern
} DStarRxEvent;

typedef void (*DStarRxCallback)(void* ctx, DStarRxEvent event, const uint8_t* data, size_t len);

typedef struct {
    uint32_t frame_syncs;
    uint32_t
        restarts; // a frame sync that interrupted a header being collected // frame syncs found (each starts a header)
    uint32_t headers_ok;
    uint32_t headers_bad;
    uint32_t late_entries; // streams joined on resyncs, without a header
    uint32_t frames;
    uint32_t resyncs; // resyncs found in place in a stream
    uint32_t resync_misses;
    uint32_t slips; // resyncs found a bit or two off, and realigned
    uint32_t ends;
    uint32_t lost;
    uint32_t inverted; // syncs found in the inverted polarity
    unsigned last_header_errors; // Viterbi disagreements on the last header
} DStarRxStats;

typedef enum {
    DStarRxHunt,
    DStarRxHeaderBits,
    DStarRxCandidate, // joined on a resync, waiting for the next one to confirm
    DStarRxStream,
} DStarRxState;

typedef struct {
    DStarRxCallback cb;
    void* ctx;
    DStarRxState state;
    uint64_t sr; // newest raw bit in bit 0
    uint8_t inv; // polarity of the current stream (XOR applied to raw bits)
    // header collection
    uint8_t hbits[DSTAR_HEADER_CODED];
    unsigned hcount;
    // stream
    uint8_t q[DSTAR_FRAME_BITS + 8]; // bits of the frame being collected (polarity applied)
    unsigned qn;
    unsigned slot; // frame due next, 0...20 (frame 0's slow data is the resync)
    unsigned misses; // consecutive missing resyncs
    unsigned frames_in_stream;
    uint32_t since_sync; // bits since the last good sync, for the candidate timeout
    DStarRxStats stats;
} DStarRx;

void dstar_rx_init(DStarRx* rx, DStarRxCallback cb, void* ctx);
void dstar_rx_reset(DStarRx* rx); // back to hunting (no event)
void dstar_rx_bit(DStarRx* rx, uint8_t bit);
static inline bool dstar_rx_busy(const DStarRx* rx) {
    return rx->state == DStarRxHeaderBits || rx->state == DStarRxStream;
}

#ifdef __cplusplus
}
#endif
