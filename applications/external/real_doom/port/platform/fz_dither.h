// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: renderer-aware conversion to the LCD gray frame, see fz_dither.c.
#ifndef FZ_DITHER_H
#define FZ_DITHER_H

#include <stdint.h>
#include "doomtype.h"
#include "fz_graymap.h"

#define FZ_SCREEN_W 128
#define FZ_SCREEN_H 64

// Gray frame: 128x64 darkness levels 0..period (up to 64), a byte a pixel,
// or with FZ_FRAME4 up to 15, 4 bits a pixel (fz_graymap.h's fz_frame_put).
// The loader flashes it onto the 1-bit LCD as subframes.
#define FZ_GRAY_FRAME_SIZE FZ_GRAY_BYTES

typedef struct {
    uint8_t period; // darkest level = number of subframes
    const uint8_t* lum_to_level; // 64 entries: level * fz_lut_scale(period) + dither fraction
} fz_gray_t;

// A pixel of the frame with this bit is the menu's (drawn over the view by
// the loader); the display goes by the level in the other bits
#define FZ_GRAY_OVERLAY 0x80 // = FZ_MENU_OVERLAY (fz_menu.h)

// src: FZ_W x FZ_H pixels (luminance + class). Columns FZ_W..127 are left at 0.
// keep_overlay: leave the menu's pixels (FZ_GRAY_OVERLAY) as they are, the
// same menu goes over the new view: redrawn, it showed the view a moment
// in between, and it flickered
void fz_dither(
    const uint8_t* src,
    uint8_t* out,
    const fz_gray_t* g,
    boolean in_game,
    boolean keep_overlay);

void fz_gray_put(uint8_t* out, int16_t x, int16_t y, uint8_t level);

#endif
