// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: renderer-aware conversion to the LCD gray frame.
 *
 * The Flipper LCD is 1-bit, but its pixels are slow: blinking one fast enough
 * shows a gray (see the loader's display thread, which flashes subframes). So
 * the frame here is a darkness level 0..period per pixel, with a 4x4 ordered
 * dither between neighbouring levels. The mapping from Doom luminance to level
 * (lum_to_level) comes from the per-device screen calibration.
 *
 * Every pixel also tells what the renderer drew there, and each class gets its
 * own treatment so the small picture stays readable:
 *   walls/flats  calibrated tone, flats a little lighter
 *   edges        darkest line where walls meet floors, ceilings or sky
 *   sprites      boosted local contrast, darkest rim, lightest 1px halo
 *
 * Runs once per Doom frame over 120x64 pixels, so it is written for speed:
 * the Flipper's frame (FZ_FRAME4) four pixels at a time; the simulator's a
 * pixel at a time, with row pointers instead of per-neighbour bound checks and
 * a sliding 3x3 sum for the sprites' local mean.
 */

#include <stdint.h>
#include <string.h>

#include "fz_dither.h"
#include "fz_graymap.h"
#include "fz_platform.h"

// 4x4 Bayer thresholds 0..15
static const uint8_t bayer4[4][4] = {
    {0, 8, 2, 10},
    {12, 4, 14, 6},
    {3, 11, 1, 9},
    {15, 7, 13, 5},
};

#define FLAT_LIFT 10 // flats drawn this much brighter (of 63)

#define CLS(p) ((p) >> FZ_CLASS_SHIFT)
#define LUM(p) ((p) & FZ_LUM_MASK)
#define SPRITE FZ_CLASS_SPRITE
#define WALL   FZ_CLASS_WALL

void fz_gray_put(uint8_t* out, int16_t x, int16_t y, uint8_t level) {
    fz_frame_put(out, x, y, level);
}

#if defined FZ_FRAME4
// Four pixels at a time, a byte each in a word (levels 0..15, scale 16).
//
// fz_level's v / 16 + (v % 16 > bayer) is (v + 15 - bayer) / 16, and v + 15
// fits a byte (15 * 16 + 15), so one addition does four pixels. What the
// renderer drew is in the pixels' top two bits: the neighbours' words give
// masks of the rims, halos and edges. Most words have none: a test skips them.
#define EACH(b)    ((b) * 0x01010101u)
#define TOPS       EACH(0x80u)
#define SPRITES(w) ((w) & ((w) << 1) & TOPS) // class 3
#define WALLS(w)   (((w) << 1) & ~(w) & TOPS) // class 1
#define FILL(m)    ((m) | ((m) - ((m) >> 7))) // 0x80 -> 0xff in each byte

_Static_assert(
    FZ_CLASS_NONE == 0 && WALL == 1 && SPRITE == 3 && FZ_CLASS_SHIFT == 6,
    "the masks above");

static inline uint32_t load4(const uint8_t* p) {
    uint32_t w;
    memcpy(&w, p, 4);
    return w;
}

// a sprite's pixel among its own: boosted local contrast (all 8 around it are
// in the frame, or it would be the rim)
static inline uint8_t sprite_lum(const uint8_t* up, const uint8_t* p, const uint8_t* down) {
    const uint32_t s =
        (load4(up - 1) & 0x3f3f3f) + (load4(p - 1) & 0x3f3f3f) + (load4(down - 1) & 0x3f3f3f);
    const int16_t mean = ((s & 255) + (s >> 8 & 255) + (s >> 16)) / 9;
    int16_t lum = LUM(*p);
    lum += (lum - mean) * 6 / 5;
    return lum < 0 ? 0 : lum > 63 ? 63 : lum;
}

static const uint32_t blank[FZ_W / 4];

// Rims, halos, edges and sprites in four pixels where there may be any.
static __attribute__((noinline, optimize("O2"))) uint32_t classes(
    uint32_t level,
    const uint32_t* up,
    const uint32_t* row,
    const uint32_t* down,
    uint32_t sprites,
    uint32_t sl,
    uint32_t sr,
    uint32_t top,
    uint32_t bottom,
    uint32_t round,
    const uint8_t* lut,
    uint32_t period) {
    const uint32_t w = *row, above = *up, below = *down;
    const uint32_t su = SPRITES(above), sd = SPRITES(below);
    const uint32_t any = su | sd | sl | sr, all = su & sd & sl & sr;
    const uint32_t wu = WALLS(above) | top, wd = WALLS(below) | bottom;
    const uint32_t halo = any & ~sprites;
    const uint32_t dark = (sprites & ~all) | (WALLS(w) & ~any & ~(wu & wd));
    uint32_t inside = sprites & all;
    for(int k = 0; inside; k++, inside >>= 8)
        if(inside & 0x80) {
            const uint8_t lum = sprite_lum(
                (const uint8_t*)up + k, (const uint8_t*)row + k, (const uint8_t*)down + k);
            const uint32_t v = (lut[lum] + (round >> 8 * k & 255)) >> 4;
            level = (level & ~(255u << 8 * k)) | v << 8 * k;
        }
    return (level & ~FILL(halo | dark)) | (EACH(period) & FILL(dark));
}

// out may be src: a row out is half a row in, so it only covers rows already
// used, but for the first few, and of those the two still needed are copies.
static inline __attribute__((always_inline, optimize("O2"))) void fz_dither_frame4(
    const uint8_t* src,
    uint8_t* out,
    const uint8_t* lut,
    const uint32_t period,
    boolean in_game) {
    // a pixel, its class included, to its tone
    // (on the stack, here and below: nothing deep is under the present, and
    // the engine's RAM is the page cache's loss)
    uint8_t tone[256];
    for(int16_t i = 0; i < 256; i++) {
        const int16_t lum = LUM(i) + (in_game && CLS(i) == FZ_CLASS_FLAT ? FLAT_LIFT : 0);
        tone[i] = lut[lum > 63 ? 63 : lum];
    }

    uint32_t copy[2][FZ_W / 4 + 1]; // this row and the one above; 0 at the end
    copy[0][FZ_W / 4] = copy[1][FZ_W / 4] = 0;
    const uint8_t* tones = tone;
    __asm__("" : "+r"(tones)); // (or each look-up adds the table's place anew)
    uint32_t* o = (uint32_t*)out;
    for(int16_t y = 0; y < FZ_H; y++) {
        const uint32_t* row = copy[y & 1];
        const uint32_t* up = copy[~y & 1];
        const uint32_t* end = row + FZ_W / 4;
        const uint8_t* down = src + (y + 1) * FZ_W;
        memcpy(copy[y & 1], down - FZ_W, FZ_W);
        // (outside the frame: a blank row, but no floor for a wall to meet)
        const uint32_t top = y == 0 ? TOPS : 0, bottom = y == FZ_H - 1 ? TOPS : 0;
        if(top) memset(copy[1], 0, FZ_W);
        if(bottom) down = (const uint8_t*)blank;
        const uint32_t bay = load4(bayer4[y & 3]), round = EACH(15u) - bay;
        uint32_t w = *row, sprites_before = 0, sprites = SPRITES(w);

        // four pixels to their levels
#define FOUR(level)                                                                             \
    {                                                                                           \
        const uint32_t after = row[1], sprites_after = SPRITES(after);                          \
        level = tones[w & 255] | tones[w >> 8 & 255] << 8 | tones[w >> 16 & 255] << 16 |        \
                (uint32_t)tones[w >> 24] << 24;                                                 \
        level = (level + round) >> 4 & EACH(15u);                                               \
        const uint32_t above = *up, below = *(const uint32_t*)down;                             \
        if(in_game && ((((w ^ above) | (w ^ below)) & EACH(0xc0u)) | sprites_before | sprites | \
                       sprites_after))                                                          \
            level = classes(                                                                    \
                level,                                                                          \
                up,                                                                             \
                row,                                                                            \
                (const uint32_t*)down,                                                          \
                sprites,                                                                        \
                sprites << 8 | sprites_before >> 24,                                            \
                sprites >> 8 | sprites_after << 24,                                             \
                top,                                                                            \
                bottom,                                                                         \
                round,                                                                          \
                lut,                                                                            \
                period);                                                                        \
        sprites_before = sprites;                                                               \
        sprites = sprites_after;                                                                \
        w = after;                                                                              \
        row++, up++, down += 4;                                                                 \
    }
        while(row < end) {
            uint32_t first, second;
            FOUR(first)
            FOUR(second)
            *o++ = first | second << 4; // (fz_graymap.h)
        }
#undef FOUR
        *o++ = 0; // the HUD's columns (fz_hud_draw, in a level)
    }
}
#else
// one blank row stands in for the rows above the first and below the last
static const uint8_t none_row[FZ_W];

// The body, inlined twice: scale is 16 up to 15 levels (the usual case), and
// a constant there turns fz_level's division and remainder into shifts.
static inline __attribute__((always_inline, optimize("O2"))) void fz_dither_frame(
    const uint8_t* src,
    uint8_t* out,
    const uint8_t* lut,
    const uint8_t period,
    const uint8_t scale,
    boolean in_game,
    boolean keep) {
    // 3x3 luminance sums for the sprites' local mean: colsum[x] holds the sum
    // of rows y-1..y+1 in column x (out-of-frame rows count as their edge row)
    static uint16_t colsum[FZ_W];
    for(int16_t x = 0; x < FZ_W; x++)
        colsum[x] = 2 * LUM(src[x]) + LUM(src[FZ_W + x]);

    for(int16_t y = 0; y < FZ_H; y++) {
        const uint8_t* row = src + y * FZ_W;
        const uint8_t* up = y > 0 ? row - FZ_W : none_row;
        const uint8_t* down = y < FZ_H - 1 ? row + FZ_W : none_row;
        const uint8_t* bay = bayer4[y & 3];
        uint8_t* o = out + y * FZ_GRAY_ROW;

        if(y > 0) {
            // slide the 3-row window down by one row
            const uint8_t* gone = y > 1 ? row - 2 * FZ_W : row - FZ_W;
            const uint8_t* come = y < FZ_H - 1 ? row + FZ_W : row;
            for(int16_t x = 0; x < FZ_W; x++)
                colsum[x] += LUM(come[x]) - LUM(gone[x]);
        }

        for(int16_t x = 0; x < FZ_W; x++) {
            const uint8_t px = row[x];
            const uint8_t cls = CLS(px);
            int16_t lum = LUM(px);
            uint8_t level;

            if(!in_game) goto tone;

            const uint8_t left = x > 0 ? CLS(row[x - 1]) : FZ_CLASS_NONE;
            const uint8_t right = x < FZ_W - 1 ? CLS(row[x + 1]) : FZ_CLASS_NONE;
            const uint8_t above = CLS(up[x]);
            const uint8_t below = CLS(down[x]);

            if(cls == SPRITE) {
                if(left != SPRITE || right != SPRITE || above != SPRITE || below != SPRITE) {
                    level = period; // rim: sprite pixels that touch something else
                    goto store;
                }
                const int16_t l = x > 0 ? x - 1 : 0, r = x < FZ_W - 1 ? x + 1 : x;
                const int16_t mean = (colsum[l] + colsum[x] + colsum[r]) / 9;
                lum += (lum - mean) * 6 / 5; // boosted local contrast
                if(lum < 0) lum = 0;
            } else if(left == SPRITE || right == SPRITE || above == SPRITE || below == SPRITE) {
                level = 0; // halo: a light gap around sprites
                goto store;
            } else if(cls == WALL && ((y < FZ_H - 1 && below != WALL) || (y > 0 && above != WALL))) {
                level = period; // geometry edge: wall next to a floor, ceiling or sky
                goto store;
            } else if(cls == FZ_CLASS_FLAT) {
                lum += FLAT_LIFT;
            }

        tone: {
            level = fz_level(lut[lum > 63 ? 63 : lum], scale, bay[x & 3]);
            if(level > period) level = period;
        }

        store:
            if(!(keep && (o[x] & FZ_GRAY_OVERLAY))) o[x] = level;
        }
    }
}
#endif

__attribute__((optimize("O2"))) void fz_dither(
    const uint8_t* src,
    uint8_t* out,
    const fz_gray_t* g,
    boolean in_game,
    boolean keep_overlay) {
#if defined FZ_FRAME4
    (void)keep_overlay; // (no menu marks in this frame)
    if(in_game)
        fz_dither_frame4(src, out, g->lum_to_level, g->period, true);
    else
        fz_dither_frame4(src, out, g->lum_to_level, g->period, false);
#else
    // No clearing first: the display thread reads this frame while it is being
    // written, and a cleared (light) frame showing through washed the grays out,
    // the more the faster Doom ran. Every pixel is overwritten in place.
    if(!in_game) // no HUD then: blank its columns
        for(int16_t y = 0; y < FZ_SCREEN_H; y++)
            for(int16_t x = FZ_W; x < FZ_SCREEN_W; x++)
                fz_frame_put(out, x, y, 0);

    const uint8_t scale = fz_lut_scale(g->period);
    if(scale == 16)
        fz_dither_frame(src, out, g->lum_to_level, g->period, 16, in_game, keep_overlay);
    else
        fz_dither_frame(src, out, g->lum_to_level, g->period, scale, in_game, keep_overlay);
#endif
}
