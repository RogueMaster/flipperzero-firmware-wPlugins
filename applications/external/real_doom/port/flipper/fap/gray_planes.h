// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: a subframe from the 4-bit frame, 32 pixels at a time
// (gray_sync.c; the test on a PC: port/graylab/test_planes.c).
#pragma once
#include <stdint.h>

#include "../../graylab/graylab_core.h"

// 4 columns x 8 rows of levels 0..15 to 4 words, one a bit of the level, each
// laid out as the LCD's pages: byte = column, bit = row. A word of the frame
// (FZ_FRAME4, fz_graymap.h) is 8 pixels of a row, the first four in the low
// halves of its bytes: `right` takes the other four. 16 words a row.
static inline __attribute__((always_inline)) void
    planes_get(uint32_t out[4], const uint32_t* rows, int right) {
    const uint32_t m = 0x0f0f0f0f;
    // rows i and i + 4 in the low and high half of each byte
#define PAIR(i)                                                        \
    (right ? (rows[(i) * 16] >> 4 & m) | (rows[((i) + 4) * 16] & ~m) : \
             (rows[(i) * 16] & m) | (rows[((i) + 4) * 16] & m) << 4)
    uint32_t a = PAIR(0), b = PAIR(1), c = PAIR(2), d = PAIR(3);
#undef PAIR
    // then each 4 x 4 bits turned over: rows of levels to planes of rows
    uint32_t t;
    t = ((a >> 1) ^ b) & 0x55555555, b ^= t, a ^= t << 1;
    t = ((c >> 1) ^ d) & 0x55555555, d ^= t, c ^= t << 1;
    t = ((a >> 2) ^ c) & 0x33333333, c ^= t, a ^= t << 2;
    t = ((b >> 2) ^ d) & 0x33333333, d ^= t, b ^= t << 2;
    out[0] = a, out[1] = b, out[2] = c, out[3] = d;
}

// Which pixels blink together. Two things to keep even in every subframe:
//  - the rows: the eye follows what moves and sees the subframes apart then,
//    and by the ranks of a 4x4 Bayer matrix a half was two dark rows, two
//    light: bands across the screen;
//  - the pixels the dither gives one level (fz_level: the first ranks of the
//    same matrix): a checkerboard of phases was the very checkerboard of
//    pixels it picks, and a whole wall of some brightness blinked as one.
// So halves are laid as bricks 2 wide, quarters by a table (searched for: each
// row and column, and each four ranks in turn, have all four phases), thirds
// and fifths, whose period is not the matrix's, by diagonals and knight's moves.
static inline int tile_phase(int n, int x, int y) {
    static const uint8_t quarters[4][4] = {{0, 1, 2, 3}, {1, 0, 3, 2}, {3, 2, 1, 0}, {2, 3, 0, 1}};
    return n == 2 ? (x >> 1) + y : n == 3 ? x + y : n == 4 ? quarters[y & 3][x & 3] : x + 2 * y;
}

// A level as the display keeps it (GrayLevel without its tones).
typedef struct {
    uint8_t k, n;
} TileLevel;

// The subframe's place in a level's period. One dark (or one light) pixel in
// n: any order will do for the pixel, and this one goes to and fro, so the
// pattern does not crawl across the screen.
static inline int tile_step(const TileLevel* g, unsigned frame) {
    static const uint8_t order4[4] = {0, 2, 1, 3}, order5[5] = {0, 2, 1, 4, 3};
    const int f = frame % g->n;
    if(g->k != 1 && g->k != g->n - 1) return f;
    return g->n == 4 ? order4[f] : g->n == 5 ? order5[f] : f;
}

// A tile is 4 columns x 8 rows, so thirds and fifths differ from tile to tile:
// 15 sets of them, the one for column i, page p is (4i + 11p) % 15 (4i + 8p
// both by 3 and, with x + 2y, 4i + 16p by 5). Kept by phase: set j has a
// level's phase j % n (halves and quarters: every tile the same).
typedef uint32_t Tiles[16][5];

static inline void tiles_by_phase(Tiles tiles, const TileLevel* pal, int count, unsigned frame) {
    for(int l = 0; l < 16; l++) {
        const TileLevel* g = &pal[l < count ? l : count - 1];
        const int step = tile_step(g, frame), turns = g->n == 3 || g->n == 5;
        for(int j = 0; j < 5; j++) {
            uint32_t w = 0;
            for(int x = 0; x < 4; x++)
                for(int y = 0; y < 8; y++)
                    if(level_on(g->k, g->n, step + (turns ? j % g->n : 0) + tile_phase(g->n, x, y)))
                        w |= 1u << (x * 8 + y);
            tiles[l][j] = w;
            if(!turns) {
                for(j = 1; j < 5; j++)
                    tiles[l][j] = w;
                break;
            }
        }
    }
}

// The same for a still picture: a level by an ordered dither, black and white.
static inline void tiles_still(Tiles tiles, int darkest) {
    for(int l = 0; l < 16; l++) {
        uint32_t w = 0;
        for(int x = 0; x < 4; x++)
            for(int y = 0; y < 8; y++)
                if(l > core_bayer[y & 3][x] * darkest / 16) w |= 1u << (x * 8 + y);
        for(int j = 0; j < 5; j++)
            tiles[l][j] = w;
    }
}

// The whole subframe, `out` the canvas buffer: set by set, each made and used
// before the next (all 15 took 1 KB).
__attribute__((optimize("O2"))) static void planes_render(
    uint32_t* out,
    const uint8_t* frame,
    const Tiles tiles,
    const TileLevel* pal,
    int count) {
    for(int set = 0; set < 15; set++) {
        uint32_t t[16];
        for(int l = 0; l < 16; l++)
            t[l] = tiles[l][pal[l < count ? l : count - 1].n == 3 ? set % 3 : set % 5];
        for(int page = 0; page < 8; page++) {
            const uint32_t* rows = (const uint32_t*)(frame + page * 8 * 64);
            for(int i = 4 * (set + 4 * page) % 15; i < 32; i += 15) { // (4 * 4 is 1 by 15)
                uint32_t p[4];
                if(i & 1)
                    planes_get(p, rows + i / 2, 1);
                else
                    planes_get(p, rows + i / 2, 0);
                const uint32_t a = p[0], b = p[1], c = p[2], d = p[3];
                const uint32_t q0 = SEL(b, SEL(a, t[0], t[1]), SEL(a, t[2], t[3]));
                const uint32_t q1 = SEL(b, SEL(a, t[4], t[5]), SEL(a, t[6], t[7]));
                const uint32_t q2 =
                    SEL(b, SEL(a, t[8], t[9]), SEL(a, t[10], t[11])); // (15: never, as 11)
                out[page * 32 + i] = SEL(d, SEL(c, q0, q1), q2);
            }
        }
    }
}
