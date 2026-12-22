#pragma once

// Reader frames off MISO, from when each pause ends: Miller decoding, and what came after the
// emulation's ATQA. No hardware here, so the host tests run it

#include "scout_xtx.h"

#include <stddef.h>
#include <string.h>

#define SCOUT_XTX_CYCLES_PER_US    (64U)
// 64 fc, half a bit, in 64 MHz cycles x100
#define SCOUT_XTX_HALF_BIT_X100    (30206U)
// A reader's pauses all sit on one grid, give or take a few fc: a quarter half-bit off is noise
#define SCOUT_XTX_GRID_SLACK_X100  ((int32_t)SCOUT_XTX_HALF_BIT_X100 / 4)
#define SCOUT_XTX_PAUSED_BYTES     (24U) // half-bits 0-191: past a 9-byte SELECT's EOF
// OTP 1's pause: 2-3 us on air, 4.6 us on MISO at a reader; a narrower one is a glitch
#define SCOUT_XTX_PAUSE_MIN_CYCLES (SCOUT_XTX_CYCLES_PER_US / 2U)
#define SCOUT_XTX_PAUSE_MAX_CYCLES (8U * SCOUT_XTX_CYCLES_PER_US)

static inline uint32_t scout_xtx_half_bits(uint32_t cycles) {
    return (cycles * 100U + SCOUT_XTX_HALF_BIT_X100 / 2U) / SCOUT_XTX_HALF_BIT_X100;
}

// Inlined, as are the bit readers: decode runs between an AUTH and +0, and FAP calls are long
static inline __attribute__((always_inline)) uint8_t scout_xtx_odd_parity(uint8_t byte) {
    byte ^= byte >> 4;
    byte ^= byte >> 2;
    byte ^= byte >> 1;
    return !(byte & 1U);
}

// Miller: bit k (from 1, after the SOF) is a 1 when a pause ends half-bit 2k + 1
static inline __attribute__((always_inline)) uint8_t
    scout_xtx_bit(const uint8_t* paused, size_t k) {
    const size_t half_bit = 2U * k + 1U;
    return (paused[half_bit >> 3] >> (half_bit & 7U)) & 1U;
}

// nbits bits from bit first, the lowest first
static inline __attribute__((always_inline)) uint8_t
    scout_xtx_byte(const uint8_t* paused, size_t first, size_t nbits) {
    uint8_t byte = 0;
    for(size_t b = 0; b < nbits; b++) {
        byte |= scout_xtx_bit(paused, first + b) << b;
    }
    return byte;
}

// Every pause where Miller puts it, and no other: X for a 1; for a 0, Z after a 0 (the SOF is
// one), none after a 1. The EOF is a 0. size: paused's bytes
static inline bool scout_xtx_miller_ok(const uint8_t* paused, size_t size, size_t bits) {
    uint8_t want[SCOUT_XTX_PAUSED_BYTES] = {1}; // the SOF's Z
    bool prev_one = false;
    for(size_t k = 1; k <= bits + 1U; k++) {
        const bool one = k <= bits && scout_xtx_bit(paused, k);
        if(one || !prev_one) {
            const size_t half_bit = one ? 2U * k + 1U : 2U * k;
            if(half_bit >= size * 8U) return false;
            want[half_bit / 8U] |= 1U << (half_bit % 8U);
        }
        prev_one = one;
    }
    return memcmp(want, paused, size) == 0;
}

// Pause ends -> a bit per half-bit from the first pause, into paused, size bytes. @return the
// frame's bits, 0 when the pauses are off one grid or run past paused; *mean, their offset from
// it. Inlined: the +0 path runs it
static inline __attribute__((always_inline)) size_t
    scout_xtx_grid(uint8_t* paused, size_t size, const uint32_t* rise, size_t n, int32_t* mean) {
    // Off the half-bit grid from the first pause, in cycles x100
    int32_t residual_sum = 0, residual_min = INT32_MAX, residual_max = INT32_MIN;
    uint32_t last = 0;
    for(size_t i = 0; i < n; i++) {
        const uint32_t since_first = rise[i] - rise[0];
        const uint32_t half_bit = scout_xtx_half_bits(since_first);
        if(half_bit >= size * 8U) return 0;
        paused[half_bit >> 3] |= 1U << (half_bit & 7U);
        const int32_t residual =
            (int32_t)(since_first * 100U) - (int32_t)(half_bit * SCOUT_XTX_HALF_BIT_X100);
        residual_sum += residual;
        if(residual < residual_min) residual_min = residual;
        if(residual > residual_max) residual_max = residual;
        last = half_bit;
    }
    *mean = residual_sum / (int32_t)n;
    if(residual_max - *mean > SCOUT_XTX_GRID_SLACK_X100 ||
       *mean - residual_min > SCOUT_XTX_GRID_SLACK_X100) {
        return 0;
    }
    // A last pause in a first half is the EOF's Z, not data
    return last < 2U ? 0U : last / 2U - (last % 2U == 0U);
}

// Whole bytes, every parity checked, the first len into data. @return the frame's bits, parity
// stripped, or 0
static inline uint8_t
    scout_xtx_decode_bytes(uint8_t* data, size_t len, const uint32_t* rise, size_t n) {
    uint8_t paused[SCOUT_XTX_PAUSED_BYTES] = {0};
    int32_t mean = 0;
    const size_t bits = scout_xtx_grid(paused, sizeof(paused), rise, n, &mean);
    if(bits < len * 9U || bits % 9U || !scout_xtx_miller_ok(paused, sizeof(paused), bits)) {
        return 0;
    }
    for(size_t i = 0; i < bits / 9U; i++) {
        const uint8_t byte = scout_xtx_byte(paused, i * 9U + 1U, 8U);
        if(scout_xtx_bit(paused, i * 9U + 9U) != scout_xtx_odd_parity(byte)) return 0;
        if(i < len) data[i] = byte;
    }
    return (uint8_t)(bits / 9U * 8U);
}

// A pause alone, from fall to rise: OTP 1's if 0.5-8 us wide
static inline void scout_xtx_lone(ScoutWatchResult* watch, uint32_t fall, uint32_t rise) {
    const uint32_t width = rise - fall;
    watch->seen = width >= SCOUT_XTX_PAUSE_MIN_CYCLES && width < SCOUT_XTX_PAUSE_MAX_CYCLES ?
                      ScoutWatchPause :
                      ScoutWatchStray;
    // Under 256: a longer low is the pin stuck
    watch->width_x10 =
        (uint8_t)((width * 10U + SCOUT_XTX_CYCLES_PER_US / 2U) / SCOUT_XTX_CYCLES_PER_US);
}

// The burst after the pauses alone, n of them ending in rise: the frame. A pause under 2.5 bits
// before it joins its burst, so no frame decodes. pause_end: the pause alone's, if watch has one
static inline void scout_xtx_watch_frame(
    ScoutWatchResult* watch,
    const uint32_t* rise,
    size_t n,
    uint32_t pause_end) {
    if(!n) return;
    watch->bits = scout_xtx_decode_bytes(watch->data, sizeof(watch->data), rise, n);
    // Both ends on the one pin, unlike the ATQA's. Within the 1.2 ms watch: under 65536 us
    if(watch->bits && watch->seen != ScoutWatchNone) {
        watch->before_us = (uint16_t)((rise[0] - pause_end) / SCOUT_XTX_CYCLES_PER_US);
    }
}

// How the watch ended. broken: MISO could not be read; n: the pauses in the burst after those
// alone. A decoded frame proves the field was on; without one, the field dropping may have made
// a pause, and with the field on, a frame may have been missed
static inline ScoutWatchResult
    scout_xtx_watch_end(ScoutWatchResult watch, bool broken, size_t n, bool field) {
    const bool lost = field && !watch.bits && (broken || n);
    if(broken || (!watch.bits && !field)) watch = (ScoutWatchResult){.seen = ScoutWatchBroken};
    watch.lost = lost;
    return watch;
}
