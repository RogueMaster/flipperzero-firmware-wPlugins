// A 5x7 font, drawn at two or three times its size for a badge's name: X11's public-domain
// "misc-fixed" 5x7, through tools/gen_font.py.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <gui/canvas.h>
#include <stdint.h>

#define MT_FONT_BIG_WIDTH  5 // a glyph's cell: four pixels of letter and one of air
#define MT_FONT_BIG_HEIGHT 7

extern const uint8_t mt_font_big[95][MT_FONT_BIG_HEIGHT];

// Draws text with its top left at x, y, each pixel a scale-sized square. Returns the
// width drawn.
int32_t mt_font_big_draw(Canvas* canvas, int32_t x, int32_t y, uint8_t scale, const char* text);
