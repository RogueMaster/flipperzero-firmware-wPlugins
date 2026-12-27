// A 4x6 font for short names: X11's public-domain "misc-fixed", through tools/gen_font.py.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>

#define MT_FONT_SMALL_WIDTH  4 // a glyph's cell: three pixels of letter and one of air
#define MT_FONT_SMALL_HEIGHT 6
#define MT_FONT_SMALL_ASCENT 5 // rows from the cell's top to the baseline

// Printable ASCII from the space on: a byte a row, bit 7 leftmost.
extern const uint8_t mt_font_small[95][MT_FONT_SMALL_HEIGHT];
