// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_header.h"

#include <furi.h>
#include "mt_icons.h"

#define MT_HEADER_TITLE_X 20 // the logo is 16 wide
#define MT_HEADER_GAP     4

void mt_view_header_draw(Canvas* canvas, const char* title, const char* right) {
    char text[48];

    canvas_set_color(canvas, ColorBlack);
    if(mt_icon_logo) canvas_draw_icon(canvas, 0, 1, mt_icon_logo);

    uint16_t right_width = 0;
    if(right && right[0]) {
        canvas_set_font(canvas, FontSecondary);
        right_width = canvas_string_width(canvas, right) + MT_HEADER_GAP;
        canvas_draw_str_aligned(canvas, 127, 10, AlignRight, AlignBottom, right);
    }

    canvas_set_font(canvas, FontPrimary);
    strlcpy(text, title, sizeof(text));
    uint16_t room = 128 - MT_HEADER_TITLE_X - right_width;
    for(size_t len = strlen(text); len && canvas_string_width(canvas, text) > room;) {
        text[--len] = '\0';
    }
    canvas_draw_str(canvas, MT_HEADER_TITLE_X, 10, text);

    canvas_draw_line(canvas, 0, 12, 127, 12);
    canvas_set_font(canvas, FontSecondary);
}

void mt_view_header_draw_title_first(Canvas* canvas, const char* title, const char* right) {
    canvas_set_font(canvas, FontPrimary);
    uint16_t title_width = canvas_string_width(canvas, title);
    if(right && right[0]) {
        canvas_set_font(canvas, FontSecondary);
        uint16_t right_width = canvas_string_width(canvas, right) + MT_HEADER_GAP;
        if(title_width > 128 - MT_HEADER_TITLE_X - right_width) right = NULL;
    }
    if(!right && title_width > 128 - MT_HEADER_TITLE_X && title_width <= 128) {
        // A long name that fits the whole width: it has it, and the logo gives way.
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 0, 10, title);
        canvas_draw_line(canvas, 0, 12, 127, 12);
        canvas_set_font(canvas, FontSecondary);
        return;
    }
    mt_view_header_draw(canvas, title, right);
}
