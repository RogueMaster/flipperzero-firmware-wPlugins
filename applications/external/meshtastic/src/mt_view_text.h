// Drawing text that may hold emoji (the pairs mt_text.h describes): the letters in the
// canvas's font, each emoji as its 16x16 picture.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>
#include <gui/canvas.h>

// A row of text that may have an emoji in it (the lists), and one of only letters.
#define MT_VIEW_TEXT_EMOJI_ROW_H 13
#define MT_VIEW_TEXT_ROW_H       10
// Where the letters' baseline is in a row that may have an emoji.
#define MT_VIEW_TEXT_EMOJI_BASE  11
// The lists: four rows of 13 are one pixel more than there is under the header, so the
// first row starts on the header's rule and keeps its content a pixel down.
#define MT_VIEW_LIST_TOP         12
#define MT_VIEW_LIST_ROWS        4

// The width of the first len bytes.
uint16_t mt_view_text_width(Canvas* canvas, const char* text, size_t len);

// How many bytes from the start fit in width; an emoji is in or out whole.
size_t mt_view_text_fit(Canvas* canvas, const char* text, uint16_t width);

// Draws the first len bytes in a row of row_h pixels whose top is y, in the canvas's
// color. In a row for emoji (13 pixels) a picture's 12 sit a pixel down from its top.
void mt_view_text_draw(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t row_h,
    const char* text,
    size_t len);

// A short name at the left of a list row, in the small font (its emoji as pictures), so
// that four letters take no more room than an emoji does. The column it is given:
#define MT_VIEW_TEXT_SHORT_COLUMN 19
void mt_view_text_draw_short(Canvas* canvas, int32_t x, int32_t y, const char* text);
