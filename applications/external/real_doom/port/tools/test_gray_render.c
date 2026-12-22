// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the display's subframes by thresholds (flipper/fap/
 * gray_render.h) on a PC, for both frame layouts, against the plain rule: a
 * pixel is dark when its level reaches the threshold of its 4x4 phase.
 *
 *   gcc -O2 -DRENDER_TU -DNAME=8 -c test_gray_render.c -o r8.o
 *   gcc -O2 -DRENDER_TU -DNAME=4 -DFZ_FRAME4 -c test_gray_render.c -o r4.o
 *   gcc -O2 test_gray_render.c r8.o r4.o -o test_gray_render && ./test_gray_render
 *
 * (port/tools/test_gray_render.sh does that.)
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAT_(a, b) a##b
#define CAT(a, b)  CAT_(a, b)

#if defined RENDER_TU
// Cortex-M4's USUB8 and SEL, with the GE flags as a global
static uint32_t ge;
static inline uint32_t __usub8(uint32_t a, uint32_t b) {
    uint32_t r = 0;
    ge = 0;
    for(int i = 0; i < 4; i++) {
        const uint32_t x = a >> 8 * i & 0xff, y = b >> 8 * i & 0xff;
        if(x >= y) ge |= 0xffu << 8 * i;
        r |= (x - y & 0xff) << 8 * i;
    }
    return r;
}
static inline uint32_t __sel(uint32_t a, uint32_t b) {
    return (a & ge) | (b & ~ge);
}

#include "../flipper/fap/gray_render.h"

void CAT(render, NAME)(const uint8_t* frame, uint32_t* out, const uint8_t thr[4][4]) {
    gray_render_thresholds(frame, out, thr);
}
void CAT(put, NAME)(uint8_t* frame, int x, int y, uint8_t level) {
    fz_frame_put(frame, x, y, level);
}
int CAT(bytes, NAME)(void) {
    return FZ_GRAY_BYTES;
}
#else

void render8(const uint8_t* frame, uint32_t* out, const uint8_t thr[4][4]);
void render4(const uint8_t* frame, uint32_t* out, const uint8_t thr[4][4]);
void put8(uint8_t* frame, int x, int y, uint8_t level);
void put4(uint8_t* frame, int x, int y, uint8_t level);
int bytes8(void);
int bytes4(void);

int main(void) {
    static uint32_t f8w[128 * 64 / 4], f4w[128 * 64 / 8]; // word aligned
    uint8_t* f8 = (uint8_t*)f8w;
    uint8_t* f4 = (uint8_t*)f4w;
    static uint8_t level[64][128];
    static uint32_t o8[256], o4[256], ref[256];
    int fails = 0, runs = 0;
    srand(1);
    if(bytes8() != 8192 || bytes4() != 4096) {
        printf("frame sizes %d, %d\n", bytes8(), bytes4());
        return 1;
    }
    for(int period = 2; period <= 15; period++)
        for(int trial = 0; trial < 200; trial++, runs++) {
            uint8_t thr[4][4];
            for(int r = 0; r < 4; r++)
                for(int c = 0; c < 4; c++)
                    thr[r][c] = 1 + rand() % period;
            memset(f8, 0, 8192);
            memset(f4, 0xff, 4096); // stale data in the other nibble
            for(int y = 0; y < 64; y++)
                for(int x = 0; x < 128; x++) {
                    level[y][x] = rand() % (period + 1);
                    // the menu's mark in the byte frame must not count
                    put8(f8, x, y, level[y][x] | (rand() & 1 ? 0x80 : 0));
                }
            for(int y = 0; y < 64; y++)
                for(int x = 0; x < 128; x++)
                    put4(f4, x, y, level[y][x]);
            uint8_t* rb = (uint8_t*)ref;
            memset(ref, 0, sizeof(ref));
            for(int y = 0; y < 64; y++)
                for(int x = 0; x < 128; x++)
                    if(level[y][x] >= thr[y & 3][x & 3]) rb[(y / 8) * 128 + x] |= 1 << (y & 7);
            render8(f8, o8, thr);
            render4(f4, o4, thr);
            if(memcmp(o8, ref, sizeof(ref)) || memcmp(o4, ref, sizeof(ref))) {
                if(fails++ < 5)
                    printf(
                        "period %d trial %d: byte frame %s, 4-bit frame %s\n",
                        period,
                        trial,
                        memcmp(o8, ref, sizeof(ref)) ? "WRONG" : "ok",
                        memcmp(o4, ref, sizeof(ref)) ? "WRONG" : "ok");
            }
        }
    printf("%d of %d subframes wrong\n", fails, runs);
    return fails != 0;
}
#endif
