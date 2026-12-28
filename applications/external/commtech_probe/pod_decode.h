/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "podracer_art.h"
#include <string.h>
typedef struct {
    const uint8_t* pod_stream; /* POD_STREAM_SIZE bytes; NULL = blank */
    uint16_t next;
    uint8_t pixels[1024];
} PodState;

/* Zero-init before first use. Model lock protects the per-view cache. */
static inline const uint8_t* pod_decode(PodState* state, uint32_t step) {
    const uint8_t* pod_stream = state->pod_stream;
    if(!pod_stream) return state->pixels;
    if(step >= POD_STEPS) step = POD_STEPS - 1;
    if(state->next > step + 1) state->next = 0;
    if(!state->next) memset(state->pixels, 0, sizeof state->pixels);
    while(state->next <= step) {
        unsigned frame = state->next++;
        unsigned pos = 0, i = pod_offsets[frame], end = pod_offsets[frame + 1];
        if(end > POD_STREAM_SIZE || i > end) goto bad;
        /* Shift the prior XBM row in place before applying the exit deltas.
           Right to left keeps both source bytes intact. */
        if(frame >= 44 && frame - 44 < sizeof pod_shift) {
            const unsigned n = pod_shift[frame - 44];
            const unsigned bytes = n / 8, bits = n % 8;
            for(unsigned y = 0; y < 64; y++) {
                uint8_t* row = state->pixels + 16 * y;
                for(int x = 15; x >= 0; x--) {
                    int src = x - (int)bytes;
                    unsigned v = src >= 0 ? (unsigned)row[src] << bits : 0;
                    if(src > 0) v |= (unsigned)row[src - 1] >> (8 - bits);
                    row[x] = (uint8_t)v;
                }
            }
        }
        if(i == end) continue;
        while(i < end) {
            unsigned op = pod_stream[i++];
            unsigned count = (op & 63u) + (op < 128 ? 1u : op < 192 ? 2u : 3u);
            if(pos + count > sizeof state->pixels) goto bad;
            if(op < 64) {
                if(i + count > end) goto bad;
                memcpy(state->pixels + pos, pod_stream + i, count);
                i += count;
            } else if(op >= 128) {
                if(i >= end) goto bad;
                unsigned arg = pod_stream[i++];
                if(op < 192) {
                    memset(state->pixels + pos, arg, count);
                } else {
                    if(!arg || arg > pos) goto bad;
                    for(unsigned j = 0; j < count; ++j)
                        state->pixels[pos + j] = state->pixels[pos + j - arg];
                }
            }
            pos += count;
        }
        if(pos != sizeof state->pixels) goto bad;
    }
    return state->pixels;
bad:
    state->next = 0;
    memset(state->pixels, 0, sizeof state->pixels);
    return state->pixels;
}
