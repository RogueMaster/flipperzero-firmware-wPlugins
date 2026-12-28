/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* TI D6 LPC speech decoding for CommTech chips. Plain C, no Flipper dependencies,
 * so it also builds on a PC. tools/d6_lpc.py is the same decoder in Python. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define D6_RATE              10040 /* measured on the real reader */
#define D6_SAMPLES_PER_FRAME 200
#define D6_MAX_PHRASES       8

/* Bits are packed LSB-first: bit i is (bits[i >> 3] >> (i & 7)) & 1. */
static inline int d6_bit(const uint8_t* bits, uint32_t i) {
    return (bits[i >> 3] >> (i & 7)) & 1;
}

typedef struct {
    uint32_t start, end; /* bit positions: first bit, one past the stop frame */
    uint16_t frames; /* including the stop frame */
} D6Phrase;

/* Find phrases the same way phrases() in tools/commtech_decode.py does. Each CommTech phrase
 * opens with a stretch of non-speech data that the real reader doesn't play, so the search scans
 * forward bit by bit for where smooth speech starts (7 voiced frames, pitch steps <= 10 codes),
 * then parses to the stop frame (>= 20 frames, loose speech score). Returns the count. */
uint32_t d6_find_phrases(const uint8_t* bits, uint32_t nbits, D6Phrase* out, uint32_t max_out);

/* Streaming synthesizer for one phrase. */
typedef struct {
    const uint8_t* bits;
    uint32_t nbits, pos, end;
    bool done;
    uint16_t n; /* sample index within the current frame */
    float e_cur, per_cur, k_cur[10];
    float e_new, per_new, k_new[10];
    bool vchange;
    float b[11];
    float phase;
    uint32_t rng;
    /* TI-style mode (set ti = true after d6_synth_start), following TI's TSP50C0x/1x design
     * manual: parameters change once per pitch period (6 samples before each pulse; every 16
     * samples when unvoiced) instead of every sample; voiced sound fades in from silence while
     * unvoiced sound starts abruptly; the phrase fades out over one frame after the stop frame. */
    bool ti;
    bool tail; /* playing the fade-out frame after the stop frame */
    float e_w, per_w, k_w[10]; /* working values (TI mode) */
} D6Synth;

void d6_synth_start(D6Synth* s, const uint8_t* bits, uint32_t nbits, const D6Phrase* p);
/* Writes up to n samples in [-1, 1]; returns how many (fewer only at the end of the phrase). */
uint32_t d6_synth_run(D6Synth* s, float* out, uint32_t n);
