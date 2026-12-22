// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: a subframe from the gray frame by thresholds (gray_display.c),
// with nothing of the firmware's: port/tools/test_gray_render.c runs it on a
// PC against the byte-a-pixel frame, with __usub8/__sel of its own.
#pragma once

#include <stdint.h>

#include "../../platform/fz_graymap.h"

// The u8g2 page layout: 8 pages of 128 bytes, a byte 8 rows of a column (bit
// b = row 8 * page + b). thr[r][c]: a pixel at row phase r, column phase c is
// dark when its level reaches it. out is word aligned, and so is frame.
//
// A byte a pixel: USUB8 compares four pixels of a row with their thresholds
// at once (a GE flag a byte where level >= threshold), SEL turns the flags
// into that row's bit in four bytes of the page: a page's 4 columns are made
// in a register and stored as a word (rdefeo's "second", dither.c).
// FZ_FRAME4: a word of a row is 8 pixels, 0..3 in the low nibbles and 4..7 in
// the high ones (fz_graymap.h): two compares a word, two words of the page.
static inline __attribute__((always_inline)) void
    gray_render_thresholds(const uint8_t* frame, uint32_t* out, const uint8_t thr[4][4]) {
    uint32_t tw[4];
    for(int r = 0; r < 4; r++)
        tw[r] = thr[r][0] | thr[r][1] << 8 | thr[r][2] << 16 | (uint32_t)thr[r][3] << 24;
    for(int page = 0; page < 8; page++) {
        const uint32_t* rows = (const uint32_t*)(frame + page * 8 * FZ_GRAY_ROW);
#if defined FZ_FRAME4
        for(int g = 0; g < 16; g++, out += 2) {
            uint32_t lo = 0, hi = 0;
            for(int b = 0; b < 8; b++) {
                const uint32_t w = rows[b * 16 + g];
                __usub8(w & 0x0f0f0f0fu, tw[b & 3]);
                lo |= __sel(0x01010101u << b, 0);
                __usub8((w >> 4) & 0x0f0f0f0fu, tw[b & 3]);
                hi |= __sel(0x01010101u << b, 0);
            }
            out[0] = lo;
            out[1] = hi;
        }
#else
        for(int x = 0; x < 32; x++, out++) {
            uint32_t dark = 0;
            for(int b = 0; b < 8; b++) {
                // & 0x7f: the menu's pixels carry a mark (FZ_MENU_OVERLAY)
                __usub8(rows[b * 32 + x] & 0x7f7f7f7fu, tw[b & 3]);
                dark |= __sel(0x01010101u << b, 0);
            }
            *out = dark;
        }
#endif
    }
}
