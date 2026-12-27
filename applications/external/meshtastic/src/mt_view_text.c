// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_text.h"
#include "mt_emoji.h"
#include "mt_font_small.h"
#include "mt_text.h"

// A picture is 12 pixels in the middle of its 16: the cell is drawn one up (the picture
// then starts a pixel into the row) and one left, and the next thing comes 14 on.
#define MT_VIEW_TEXT_EMOJI_ADVANCE 14
#define MT_VIEW_TEXT_EMOJI_DX      (-1)
#define MT_VIEW_TEXT_EMOJI_DY      (-1)

uint16_t mt_view_text_width(Canvas* canvas, const char* text, size_t len) {
    uint16_t width = 0;
    for(size_t i = 0; i < len && text[i];) {
        if(mt_text_emoji_at(text + i, NULL)) {
            width += MT_VIEW_TEXT_EMOJI_ADVANCE;
            i += 2;
        } else {
            width += canvas_glyph_width(canvas, (uint8_t)text[i]);
            i++;
        }
    }
    return width;
}

size_t mt_view_text_fit(Canvas* canvas, const char* text, uint16_t width) {
    uint16_t used = 0;
    size_t i = 0;
    while(text[i]) {
        bool emoji = mt_text_emoji_at(text + i, NULL);
        used += emoji ? MT_VIEW_TEXT_EMOJI_ADVANCE : canvas_glyph_width(canvas, (uint8_t)text[i]);
        if(used > width) break;
        i += emoji ? 2 : 1;
    }
    return i;
}

// One emoji picture with its glyph's corner at x, y + 1: dot by dot, in the canvas's
// color (canvas_draw_xbm paints the whole cell when the color is white, which a
// highlighted row's is).
static void mt_view_text_draw_emoji(Canvas* canvas, int32_t x, int32_t y, uint16_t index) {
    uint8_t xbm[MT_EMOJI_BYTES];
    if(!mt_emoji_picture(index, xbm)) {
        canvas_draw_frame(canvas, x + 2, y + 2, 9, 9);
        return;
    }
    for(uint8_t row = 0; row < MT_EMOJI_SIZE; row++) {
        uint16_t bits = (uint16_t)(xbm[row * 2] | (xbm[row * 2 + 1] << 8));
        for(uint8_t col = 0; bits; col++, bits >>= 1) {
            if(bits & 1) {
                canvas_draw_dot(
                    canvas, x + MT_VIEW_TEXT_EMOJI_DX + col, y + MT_VIEW_TEXT_EMOJI_DY + row);
            }
        }
    }
}

void mt_view_text_draw_short(Canvas* canvas, int32_t x, int32_t y, const char* text) {
    // On the same baseline as the row's other text.
    int32_t top = y + MT_VIEW_TEXT_EMOJI_BASE - MT_FONT_SMALL_ASCENT;
    for(size_t i = 0; text[i];) {
        uint16_t index;
        if(mt_text_emoji_at(text + i, &index)) {
            mt_view_text_draw_emoji(canvas, x, y, index);
            x += MT_VIEW_TEXT_EMOJI_ADVANCE;
            i += 2;
            continue;
        }
        uint8_t c = (uint8_t)text[i++];
        if(c < 0x20 || c > 0x7E) continue;
        const uint8_t* glyph = mt_font_small[c - 0x20];
        for(uint8_t row = 0; row < MT_FONT_SMALL_HEIGHT; row++) {
            for(uint8_t col = 0; col < MT_FONT_SMALL_WIDTH; col++) {
                if(glyph[row] & (0x80 >> col)) canvas_draw_dot(canvas, x + col, top + row);
            }
        }
        x += MT_FONT_SMALL_WIDTH;
    }
}

void mt_view_text_draw(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t row_h,
    const char* text,
    size_t len) {
    char run[64];
    int32_t baseline = y + (row_h >= MT_VIEW_TEXT_EMOJI_ROW_H ? MT_VIEW_TEXT_EMOJI_BASE : 8);
    size_t i = 0;
    while(i < len && text[i]) {
        uint16_t index;
        if(mt_text_emoji_at(text + i, &index)) {
            mt_view_text_draw_emoji(canvas, x, y, index);
            x += MT_VIEW_TEXT_EMOJI_ADVANCE;
            i += 2;
            continue;
        }
        size_t n = 0;
        while(i < len && text[i] && !((uint8_t)text[i] & 0x80) && n < sizeof(run) - 1) {
            run[n++] = text[i++];
        }
        if(!n) { // half a pair: should not be there; never stand still
            i++;
            continue;
        }
        run[n] = '\0';
        canvas_draw_str(canvas, x, baseline, run);
        x += canvas_string_width(canvas, run);
    }
}
