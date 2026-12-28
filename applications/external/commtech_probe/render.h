/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Turns a phrase into 8-bit PCM for the piezo, a piece at a time while it plays, so a phrase needs
 * a few KB of memory however long it is. Plain C, so it also builds on a PC. */
#pragma once
#include "d6.h"

typedef struct {
    float emph; /* treble boost: y[n] = x[n] - emph * x[n-1]; 0 = off */
    float level_pct; /* scale so this fraction of samples fits; above it, clip. 1.0 = scale to the peak */
    bool ti; /* TI-style synthesis timing (see D6Synth in d6.h) */
    bool smooth; /* 2x upsampling through a 4.5 kHz low-pass, played at 20 kHz (as TI's DAC does) */
} RenderOpts;

#define RENDER_BLOCK 64

typedef struct {
    const uint8_t* bits;
    uint32_t nbits;
    const D6Phrase* ph;
    RenderOpts o;
    D6Synth sy;
    float prev, x1, x2, y1, y2; /* the output stage's memory */
    float b0, b1, b2, a1, a2; /* its low-pass */
    float gain;
    uint32_t n, ramp,
        down; /* samples written; length of the ramps; samples of the last ramp written */
    float in[RENDER_BLOCK]; /* synthesized, not yet used: in[at..have) */
    uint32_t have, at;
    float out[2]; /* the output stage gives 1 or 2 samples at a time: out[out_at..out_n) */
    uint32_t out_n, out_at;
    uint16_t hist[256];
} Render;

/* Gets a phrase ready: synthesizes it once or twice to find the level. bits and ph must stay. */
void render_start(
    Render* r,
    const uint8_t* bits,
    uint32_t nbits,
    const D6Phrase* ph,
    const RenderOpts* o);
/* The next samples, up to max. Fewer than max: the phrase has ended. */
uint32_t render_read(Render* r, uint8_t* pcm, uint32_t max);
