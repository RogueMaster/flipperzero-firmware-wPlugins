/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "render.h"

#include <math.h>
#include <string.h>

/* The speaker pin idles at 0; going straight to the mid level (128) clicks. Ramp in and out. */
#define RAMP_MS 50

/* Back to the start of the phrase, with the output stage at rest. */
static void rewind_phrase(Render* r) {
    d6_synth_start(&r->sy, r->bits, r->nbits, r->ph);
    r->sy.ti = r->o.ti;
    r->prev = r->x1 = r->x2 = r->y1 = r->y2 = 0;
    r->have = r->at = r->out_n = r->out_at = 0;
}

/* Output stage after the synthesizer: treble boost, then (smooth) 2x upsampling + low-pass. One
 * synthesized sample in, 1 (or 2 if smooth) samples to r->out. */
static void output_stage(Render* r, float in) {
    const float y = in - r->o.emph * r->prev;
    r->prev = in;
    r->out_at = 0;
    r->out_n = r->o.smooth ? 2 : 1;
    if(!r->o.smooth) {
        r->out[0] = y;
        return;
    }
    for(uint32_t k = 0; k < 2; k++) {
        const float v = r->b0 * y + r->b1 * r->x1 + r->b2 * r->x2 - r->a1 * r->y1 - r->a2 * r->y2;
        r->x2 = r->x1;
        r->x1 = y;
        r->y2 = r->y1;
        r->y1 = v;
        r->out[k] = v;
    }
}

/* The next sample; false at the end of the phrase. */
static bool next(Render* r, float* v) {
    if(r->out_at == r->out_n) {
        if(r->at == r->have) {
            r->at = 0;
            r->have = d6_synth_run(&r->sy, r->in, RENDER_BLOCK);
            if(!r->have) return false;
        }
        output_stage(r, r->in[r->at++]);
    }
    *v = r->out[r->out_at++];
    return true;
}

void render_start(
    Render* r,
    const uint8_t* bits,
    uint32_t nbits,
    const D6Phrase* ph,
    const RenderOpts* o) {
    memset(r, 0, sizeof(*r));
    r->bits = bits;
    r->nbits = nbits;
    r->ph = ph;
    r->o = *o;
    r->ramp = RAMP_MS * 10 * (o->smooth ? 2 : 1);
    /* 2-pole Butterworth low-pass, 4.5 kHz at 20,080 Hz (RBJ cookbook) */
    const float w = 2.0f * (float)M_PI * 4500.0f / (2.0f * D6_RATE), c = cosf(w);
    const float al = sinf(w) / (2.0f * 0.70710678f), a0 = 1.0f + al;
    r->b0 = (1.0f - c) / 2.0f / a0;
    r->b1 = (1.0f - c) / a0;
    r->b2 = r->b0;
    r->a1 = -2.0f * c / a0;
    r->a2 = (1.0f - al) / a0;

    float peak = 1e-6f, v;
    rewind_phrase(r);
    while(next(r, &v)) {
        const float a = v < 0 ? -v : v;
        if(a > peak) peak = a;
    }
    float level = peak;
    if(o->level_pct < 1.0f) {
        uint32_t total = 0;
        rewind_phrase(r);
        while(next(r, &v)) {
            uint32_t bin = (uint32_t)((v < 0 ? -v : v) / peak * 255.0f);
            if(bin > 255) bin = 255;
            if(r->hist[bin] < 0xFFFF) r->hist[bin]++;
            total++;
        }
        const uint32_t want = (uint32_t)((float)total * o->level_pct);
        uint32_t acc = 0, bin = 0;
        for(; bin < 256; bin++) {
            acc += r->hist[bin];
            if(acc >= want) break;
        }
        level = peak * (float)(bin + 1) / 256.0f;
    }
    r->gain = 127.0f / level;
    rewind_phrase(r);
}

uint32_t render_read(Render* r, uint8_t* pcm, uint32_t max) {
    uint32_t n = 0;
    float y;
    for(; n < max && r->n < r->ramp; r->n++)
        pcm[n++] = (uint8_t)(128 * r->n / r->ramp);
    while(n < max && !r->down && next(r, &y)) {
        const int v = 128 + (int)(y * r->gain);
        pcm[n++] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
    for(; n < max && r->down < r->ramp; r->down++)
        pcm[n++] = (uint8_t)(128 - 128 * (r->down + 1) / r->ramp);
    return n;
}
