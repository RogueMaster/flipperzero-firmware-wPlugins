#include "dstar_rx.h"

#include <string.h>

// Frame sync with the last 16 bits of the 1010... bit sync before it.
#define PRE_PATTERN 0xAAAAull
#define PRE_MASK    0xFFFFull
#define SYNC_MASK   0x7FFFull
#define RESYNC_MASK 0xFFFFFFull
#define END_MASK    0xFFFFFFFFFFFFull

// Thresholds (bit errors allowed)
#define HUNT_SYNC_ERRS     1 // in the 15-bit frame sync
#define HUNT_PRE_ERRS      2 // in the 16 bit-sync bits before it
#define STREAM_SYNC_ERRS   0 // a fresh frame sync inside a stream (31 bits, exact)
#define HUNT_RESYNC_ERRS   0 // joining late: first resync must be exact
#define CAND_RESYNC_ERRS   2 // ...and the one 21 frames later close
#define STREAM_RESYNC_ERRS 3
#define END_ERRS           3
#define MAX_MISSES         2 // consecutive missing resyncs before "lost"

static inline unsigned errs(uint64_t v, uint64_t pattern, uint64_t mask) {
    return dstar_popcount64((v ^ pattern) & mask);
}

void dstar_rx_init(DStarRx* rx, DStarRxCallback cb, void* ctx) {
    memset(rx, 0, sizeof(*rx));
    rx->cb = cb;
    rx->ctx = ctx;
    dstar_rx_reset(rx);
}

void dstar_rx_reset(DStarRx* rx) {
    rx->state = DStarRxHunt;
    rx->hcount = 0;
    rx->qn = 0;
    rx->slot = 0;
    rx->misses = 0;
    rx->frames_in_stream = 0;
    rx->since_sync = 0;
}

static void emit(DStarRx* rx, DStarRxEvent ev, const uint8_t* data, size_t len) {
    if(rx->cb) rx->cb(rx->ctx, ev, data, len);
}

static bool frame_sync_found(uint64_t v, unsigned sync_errs, unsigned pre_errs) {
    return errs(v, DSTAR_FRAME_SYNC, SYNC_MASK) <= sync_errs &&
           errs(v >> DSTAR_FRAME_SYNC_BITS, PRE_PATTERN, PRE_MASK) <= pre_errs;
}

static void start_header(DStarRx* rx, uint8_t inv) {
    rx->inv = inv;
    rx->state = DStarRxHeaderBits;
    rx->hcount = 0;
    rx->stats.frame_syncs++;
    if(inv) rx->stats.inverted++;
}

static void start_stream(DStarRx* rx, DStarRxState state, unsigned slot) {
    rx->state = state;
    rx->qn = 0;
    rx->slot = slot;
    rx->misses = 0;
    rx->frames_in_stream = 0;
    rx->since_sync = 0;
}

static void hunt(DStarRx* rx) {
    for(uint8_t inv = 0; inv < 2; inv++) {
        uint64_t v = inv ? ~rx->sr : rx->sr;
        if(frame_sync_found(v, HUNT_SYNC_ERRS, HUNT_PRE_ERRS)) {
            start_header(rx, inv);
            return;
        }
    }
    for(uint8_t inv = 0; inv < 2; inv++) {
        uint64_t v = inv ? ~rx->sr : rx->sr;
        if(errs(v, DSTAR_RESYNC, RESYNC_MASK) <= HUNT_RESYNC_ERRS) {
            rx->inv = inv;
            // The resync just ended frame 0; frame 1 starts with the next bit.
            start_stream(rx, DStarRxCandidate, 1);
            return;
        }
    }
}

static void header_done(DStarRx* rx) {
    uint8_t h[DSTAR_HEADER_LEN];
    rx->stats.last_header_errors = dstar_header_decode(rx->hbits, h);
    if(dstar_header_crc_ok(h)) {
        rx->stats.headers_ok++;
        emit(rx, DStarRxHeader, h, sizeof(h));
        start_stream(rx, DStarRxStream, 0);
    } else {
        // Noise can fake a frame sync now and then. Only a resync where the
        // first frame's slow data should be confirms the stream; the host then
        // joins from the slow-data header copy (late entry).
        rx->stats.headers_bad++;
        emit(rx, DStarRxHeaderBad, h, sizeof(h));
        start_stream(rx, DStarRxCandidate, 0);
    }
}

static void pack(const uint8_t* bits, unsigned n, uint8_t* out) {
    memset(out, 0, (n + 7) / 8);
    for(unsigned i = 0; i < n; i++)
        if(bits[i]) out[i >> 3] |= (uint8_t)(1u << (i & 7));
}

static void emit_frame(DStarRx* rx, const uint8_t* voice_bits, const uint8_t* slow_bytes_or_null) {
    uint8_t f[DSTAR_FRAME_LEN];
    pack(voice_bits, DSTAR_VOICE_BITS + (slow_bytes_or_null ? 0 : DSTAR_SLOW_BITS), f);
    if(slow_bytes_or_null) memcpy(f + 9, slow_bytes_or_null, 3);
    rx->stats.frames++;
    rx->frames_in_stream++;
    emit(rx, DStarRxData, f, sizeof(f));
}

static void consume(DStarRx* rx, unsigned n) {
    if(n >= rx->qn) {
        rx->qn = 0;
        return;
    }
    memmove(rx->q, rx->q + n, rx->qn - n);
    rx->qn -= n;
}

static unsigned q_errs(const DStarRx* rx, int at, uint64_t pattern, unsigned bits) {
    unsigned e = 0;
    for(unsigned i = 0; i < bits; i++) {
        uint8_t want = (pattern >> (bits - 1 - i)) & 1;
        if(rx->q[at + (int)i] != want) e++;
    }
    return e;
}

static void stream_bit(DStarRx* rx, uint8_t b) {
    uint64_t v = rx->inv ? ~rx->sr : rx->sr;
    rx->since_sync++;

    // A new transmission's frame sync (exact) ends this stream.
    if(frame_sync_found(v, STREAM_SYNC_ERRS, 0)) {
        if(rx->state == DStarRxStream) {
            rx->stats.lost++;
            emit(rx, DStarRxLost, NULL, 0);
        }
        start_header(rx, rx->inv);
        return;
    }
    // The end pattern, wherever it falls.
    if(rx->state == DStarRxStream && errs(v, DSTAR_END, END_MASK) <= END_ERRS) {
        rx->stats.ends++;
        emit(rx, DStarRxEnd, NULL, 0);
        dstar_rx_reset(rx);
        return;
    }

    rx->q[rx->qn++] = b;
    unsigned need = rx->slot == 0 ? DSTAR_FRAME_BITS + 2 : DSTAR_FRAME_BITS;
    if(rx->qn < need) return;

    if(rx->slot != 0) {
        if(rx->state == DStarRxStream) emit_frame(rx, rx->q, NULL);
        consume(rx, DSTAR_FRAME_BITS);
        rx->slot = (rx->slot + 1) % DSTAR_SUPERFRAME;
        return;
    }

    // Frame 0: its slow data should be the resync. Allow it a bit or two off.
    static const int shifts[] = {0, -1, 1, -2, 2};
    const bool cand = rx->state == DStarRxCandidate;
    const unsigned limit = cand ? CAND_RESYNC_ERRS : STREAM_RESYNC_ERRS;
    const unsigned reach = cand ? 1 : 2;
    unsigned best_e = 99;
    int best_d = 0;
    for(unsigned i = 0; i < sizeof(shifts) / sizeof(shifts[0]); i++) {
        int d = shifts[i];
        if((unsigned)(d < 0 ? -d : d) > reach) continue;
        unsigned e = q_errs(rx, (int)DSTAR_VOICE_BITS + d, DSTAR_RESYNC, DSTAR_RESYNC_BITS);
        if(e < best_e) {
            best_e = e;
            best_d = d;
        }
    }

    if(best_e <= limit) {
        if(cand) {
            rx->state = DStarRxStream;
            rx->stats.late_entries++;
        }
        if(best_d != 0) rx->stats.slips++;
        rx->stats.resyncs++;
        rx->misses = 0;
        rx->since_sync = 0;
        // The resync is sent as exact bytes so the host's late entry
        // (which compares them) works.
        emit_frame(rx, rx->q + (best_d > 0 ? best_d : 0), dstar_resync_bytes);
        consume(rx, (unsigned)((int)DSTAR_FRAME_BITS + best_d));
        rx->slot = 1;
        return;
    }

    if(cand) {
        dstar_rx_reset(rx);
        return;
    }
    rx->stats.resync_misses++;
    if(++rx->misses >= MAX_MISSES) {
        rx->stats.lost++;
        emit(rx, DStarRxLost, NULL, 0);
        dstar_rx_reset(rx);
        return;
    }
    emit_frame(rx, rx->q, dstar_resync_bytes);
    consume(rx, DSTAR_FRAME_BITS);
    rx->slot = 1;
}

void dstar_rx_bit(DStarRx* rx, uint8_t bit) {
    bit &= 1;
    rx->sr = (rx->sr << 1) | bit;
    switch(rx->state) {
    case DStarRxHunt:
        hunt(rx);
        break;
    case DStarRxHeaderBits:
        // Noise fakes a frame sync every couple of minutes, and collecting its "header"
        // takes 137 ms. An exact preamble + frame sync seen meanwhile is the real thing
        // (header bits imitate all 31 by chance about once in a million headers): restart.
        for(uint8_t inv = 0; inv < 2; inv++) {
            if(frame_sync_found(inv ? ~rx->sr : rx->sr, 0, 0)) {
                rx->stats.restarts++;
                start_header(rx, inv);
                return;
            }
        }
        rx->hbits[rx->hcount++] = bit ^ rx->inv;
        if(rx->hcount == DSTAR_HEADER_CODED) header_done(rx);
        break;
    case DStarRxCandidate:
    case DStarRxStream:
        stream_bit(rx, bit ^ rx->inv);
        break;
    }
}
