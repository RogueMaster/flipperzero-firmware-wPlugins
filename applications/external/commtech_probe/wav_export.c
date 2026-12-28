/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "wav_export.h"

#include <stdlib.h>
#include <string.h>

#define BLOCK 256

typedef struct {
    D6Synth synth;
    float in[BLOCK];
    int16_t out[BLOCK];
} Work;

static void put32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static void header(uint8_t* h, uint32_t samples) {
    const uint32_t bytes = samples * 2;
    memcpy(h, "RIFF\0\0\0\0WAVEfmt ", 16);
    put32(h + 4, WAV_HEADER - 8 + bytes);
    put32(h + 16, 16); /* size of the fmt part */
    put32(h + 20, 1 | 1 << 16); /* PCM, one channel */
    put32(h + 24, D6_RATE);
    put32(h + 28, D6_RATE * 2); /* bytes a second */
    put32(h + 32, 2 | 16 << 16); /* bytes a sample, bits a sample */
    memcpy(h + 36, "data", 4);
    put32(h + 40, bytes);
}

static void start(Work* w, const uint8_t* bits, uint32_t nbits, const D6Phrase* p, bool ti) {
    d6_synth_start(&w->synth, bits, nbits, p);
    w->synth.ti = ti;
}

bool wav_export(
    const uint8_t* bits,
    uint32_t nbits,
    const D6Phrase* p,
    bool ti,
    WavWrite write,
    void* ctx) {
    Work* w = malloc(sizeof(Work));
    if(!w) return false;
    uint32_t n, samples = 0;
    float peak = 1e-6f;
    start(w, bits, nbits, p, ti);
    while((n = d6_synth_run(&w->synth, w->in, BLOCK)) > 0) {
        samples += n;
        for(uint32_t i = 0; i < n; i++) {
            const float a = w->in[i] < 0 ? -w->in[i] : w->in[i];
            if(a > peak) peak = a;
        }
    }

    uint8_t h[WAV_HEADER];
    header(h, samples);
    bool ok = write(ctx, h, sizeof(h));
    const float gain = 0.9f * 32767.0f / peak; /* just under full scale, as tools/d6_lpc.py does */
    start(w, bits, nbits, p, ti);
    while(ok && (n = d6_synth_run(&w->synth, w->in, BLOCK)) > 0) {
        for(uint32_t i = 0; i < n; i++)
            w->out[i] = (int16_t)(w->in[i] * gain);
        ok = write(ctx, w->out, n * 2);
    }
    free(w);
    return ok;
}
