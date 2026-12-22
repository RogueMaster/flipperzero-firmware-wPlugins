// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// Gray Lab: what needs no hardware (test_core.c runs it on a PC).
#pragma once
#include <stdint.h>
#include <string.h>

// ---- the scan ------------------------------------------------------------
// The ST7567 shows its RAM line by line, 65 lines a frame (64 and the icons'),
// reading each line's RAM as it gets there.
#define SCAN_LINES 65

// When to write page k, in half lines from the frame's first line: page k may
// change from the end of its scan (line 8k + 8) to its next (65 + 8k), and
// this is the middle: 28 lines (5.8 ms) of phase error either way are harmless.
#define PAGE_HALF_LINES(k) (16 * (k) + 73)

// ---- the pixel -----------------------------------------------------------
// Darkness goes to 1 or to 0 exponentially, each way with its own time.
typedef struct {
    float rise_ms, fall_ms; // to half way (what the scope measures)
} PixelResponse;

// exp(-x), x >= 0, without libm
static inline float core_exp_neg(float x) {
    float y = 1.0f - x / 256.0f;
    if(y < 0) return 0;
    for(int i = 0; i < 8; i++)
        y *= y;
    return y;
}

// A level: dark in k of every n frames, evenly spread.
typedef struct GrayLevel {
    uint8_t k, n;
    float mean, ripple; // on the panel, 0..1
} GrayLevel;

static inline int level_on(int k, int n, unsigned frame) {
    return (int)(frame % n * k % n) < k;
}

static inline void level_simulate(GrayLevel* l, const PixelResponse* r, float frame_ms) {
    const float up = core_exp_neg(frame_ms * 0.6931f / r->rise_ms);
    const float down = core_exp_neg(frame_ms * 0.6931f / r->fall_ms);
    float y = (float)l->k / l->n, sum = 0, lo = 1, hi = 0;
    for(int f = 0; f < 80 * l->n; f++) {
        // (the mean over a frame, not its end: the pixel moves all through it)
        const float before = y;
        y = level_on(l->k, l->n, f) ? 1 - (1 - y) * up : y * down;
        if(f < 72 * l->n) continue;
        sum += (before + y) / 2;
        if(y < lo) lo = y;
        if(y > hi) hi = y;
    }
    l->mean = sum / (8 * l->n);
    l->ripple = hi - lo;
}

// The palette: every fraction with a period up to max_n frames, by the mean
// darkness the panel really gives. Short periods: the slowest blink is
// rate / max_n (15 Hz at 5), where k of 8 has 9.4 Hz.
#define MAX_LEVELS 16
static inline int palette_make(GrayLevel* out, int max_n, const PixelResponse* r, float frame_ms) {
    int count = 0;
    out[count++] = (GrayLevel){0, 1, 0, 0};
    for(int n = 2; n <= max_n; n++)
        for(int k = 1; k < n; k++) {
            int a = k, b = n;
            while(b) {
                const int t = a % b;
                a = b;
                b = t;
            }
            if(a != 1 || count == MAX_LEVELS - 1) continue; // (2/4 is 1/2)
            GrayLevel l = {k, n, 0, 0};
            level_simulate(&l, r, frame_ms);
            int i = count++;
            for(; i > 0 && out[i - 1].mean > l.mean; i--)
                out[i] = out[i - 1];
            out[i] = l;
        }
    out[count++] = (GrayLevel){1, 1, 1, 0};
    return count;
}

// ---- the picture ---------------------------------------------------------
static const uint8_t core_bayer[4][4] =
    {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// The frame: a level's number 0..15 a pixel as 4 bit planes, each laid out as
// the LCD's pages, so 4 columns x 8 rows are one word of each plane.
typedef struct {
    uint32_t plane[4][256];
} GrayFrame;

// darkness 0..1 at (x, y): one of the two levels around it, by a 4x4 dither
static inline void
    frame_put(GrayFrame* f, const GrayLevel* pal, int count, int x, int y, float dark) {
    int l = 0;
    while(l < count - 2 && dark >= pal[l + 1].mean)
        l++;
    const float part = (dark - pal[l].mean) / (pal[l + 1].mean - pal[l].mean);
    if(part * 16 > core_bayer[y & 3][x & 3] + 0.5f) l++;
    const uint32_t bit = 1u << ((x & 3) * 8 + (y & 7));
    const int w = y / 8 * 32 + x / 4;
    for(int p = 0; p < 4; p++)
        if(l >> p & 1)
            f->plane[p][w] |= bit;
        else
            f->plane[p][w] &= ~bit;
}

// A level's dark pixels in this frame, for 4 columns x 8 rows: the phases of
// a 4x4 block are the 16 Bayer ranks, so neighbours never blink together.
static inline void tiles_make(uint32_t tile[16], const GrayLevel* pal, int count, unsigned frame) {
    for(int l = 0; l < 16; l++) {
        uint32_t w = 0;
        const GrayLevel* g = &pal[l < count ? l : count - 1];
        for(int x = 0; x < 4; x++)
            for(int y = 0; y < 4; y++)
                if(level_on(g->k, g->n, frame % g->n + core_bayer[y][x]))
                    w |= 0x11u << (x * 8 + y);
        tile[l] = w;
    }
}

// Page k of a frame: for each of 32 words, the 16 tiles through a tree of
// selections by the 4 planes: 32 pixels at once, any pattern a level.
#define SEL(m, a, b) ((a) ^ (((a) ^ (b)) & (m))) // m ? b : a
static inline void
    page_render(uint32_t out[32], const GrayFrame* f, const uint32_t t[16], int page) {
    for(int i = 0; i < 32; i++) {
        const int w = page * 32 + i;
        const uint32_t a = f->plane[0][w], b = f->plane[1][w], c = f->plane[2][w],
                       d = f->plane[3][w];
        const uint32_t q0 = SEL(b, SEL(a, t[0], t[1]), SEL(a, t[2], t[3]));
        const uint32_t q1 = SEL(b, SEL(a, t[4], t[5]), SEL(a, t[6], t[7]));
        const uint32_t q2 = SEL(b, SEL(a, t[8], t[9]), SEL(a, t[10], t[11]));
        const uint32_t q3 = SEL(b, SEL(a, t[12], t[13]), SEL(a, t[14], t[15]));
        out[i] = SEL(d, SEL(c, q0, q1), SEL(c, q2, q3));
    }
}

// ---- the response scope --------------------------------------------------
// 32 groups of 4 columns, all driven 16 frames dark, 16 light, each a frame
// ahead of the one before. At the strobe (frame % 32 == 0) group g has been
// dark for g frames (g < 16) or light for g - 16: the whole curve at once.
#define SCOPE_CYCLE 32
static inline int scope_on(int group, unsigned frame) {
    return (frame + group) % SCOPE_CYCLE < SCOPE_CYCLE / 2;
}

// log2 for 1..2
static inline float core_log2(float x) {
    const float z = (x - 1) / (x + 1), z2 = z * z;
    return 2.885390f * z * (1 + z2 / 3 + z2 * z2 / 5 + z2 * z2 * z2 / 7);
}

// The half times from when the scope showed half dark. A slow pixel does not
// get to the end in its 16 frames, so it starts back from part of the way and
// passes the half sooner than from a full start: both ends are found together.
static inline PixelResponse response_solve(float dark_ms, float light_ms, float frame_ms) {
    const float half = SCOPE_CYCLE / 2 * frame_ms;
    PixelResponse r = {dark_ms, light_ms};
    float lo = 0, hi = 1;
    for(int i = 0; i < 60; i++) {
        const float a = core_log2(2 * (1 - lo)), b = core_log2(2 * hi);
        if(a < 0.1f || b < 0.1f) break; // (never near its ends: too slow to tell)
        r.rise_ms = dark_ms / a;
        r.fall_ms = light_ms / b;
        hi = 1 - (1 - lo) * core_exp_neg(half * 0.6931f / r.rise_ms);
        lo = hi * core_exp_neg(half * 0.6931f / r.fall_ms);
    }
    return r;
}
