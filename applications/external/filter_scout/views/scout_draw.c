#include "scout_draw.h"

#include <furi.h>

#define SCOUT_TAB_PAD   (4)
#define SCOUT_TAB_ARROW (6)
#define SCOUT_FIT_MAX   (32)

void scout_draw_arrow(Canvas* canvas, int32_t x, int32_t y, bool left) {
    for(int32_t i = 0; i < 3; i++) {
        const int32_t column = left ? x + 2 - i : x + i;
        canvas_draw_line(canvas, column, y + i, column, y + 6 - i);
    }
}

// The tab sits on the rule and runs off the screen edge, so only its inner side is rounded.
// @return its width
static int32_t scout_draw_tab(Canvas* canvas, const char* tab, bool left) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t width = canvas_string_width(canvas, tab) + 2 * SCOUT_TAB_PAD + SCOUT_TAB_ARROW;
    const int32_t x = left ? 0 : 128 - width;
    canvas_draw_rbox(canvas, x, 0, width, SCOUT_HEADER_BOTTOM + 1, 3);
    canvas_draw_box(canvas, left ? x : x + 3, 0, width - 3, SCOUT_HEADER_BOTTOM + 1);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, x + SCOUT_TAB_PAD + (left ? SCOUT_TAB_ARROW : 0), 10, tab);
    scout_draw_arrow(canvas, left ? x + SCOUT_TAB_PAD : x + width - SCOUT_TAB_PAD - 3, 3, left);
    canvas_set_color(canvas, ColorBlack);
    return width;
}

void scout_draw_header(Canvas* canvas, const char* title, const char* left, const char* right) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 0, SCOUT_HEADER_BOTTOM, 127, SCOUT_HEADER_BOTTOM);
    int32_t title_x = 2;
    if(left && left[0]) title_x += scout_draw_tab(canvas, left, true) + 1;
    if(right && right[0]) scout_draw_tab(canvas, right, false);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, title_x, 11, title);
}

// Draw str in the current font, cut and ended with ".." when wider than width. One pass over
// the glyphs: it runs on every redraw of the scan screen
static void
    scout_draw_str_fit(Canvas* canvas, int32_t x, int32_t y, const char* str, int32_t width) {
    if((int32_t)canvas_string_width(canvas, str) <= width) {
        canvas_draw_str(canvas, x, y, str);
        return;
    }
    const int32_t room = width - 2 * (int32_t)canvas_glyph_width(canvas, '.');
    char buf[SCOUT_FIT_MAX + 3]; // room for ".." after the longest prefix kept
    size_t len = 0;
    for(int32_t used = 0; len < SCOUT_FIT_MAX && str[len]; len++) {
        used += (int32_t)canvas_glyph_width(canvas, (uint8_t)str[len]);
        if(used > room) break;
        buf[len] = str[len];
    }
    memcpy(buf + len, "..", 3);
    canvas_draw_str(canvas, x, y, buf);
}

void scout_draw_header_info(Canvas* canvas, const char* title, const char* info) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    const int32_t info_width = canvas_string_width(canvas, info);
    canvas_draw_str(canvas, 127 - info_width, 10, info);
    canvas_set_font(canvas, FontPrimary);
    scout_draw_str_fit(canvas, 2, 11, title, 128 - 2 - info_width - 6);
    canvas_draw_line(canvas, 0, SCOUT_HEADER_BOTTOM, 127, SCOUT_HEADER_BOTTOM);
}

void scout_draw_glyph(Canvas* canvas, ScoutGlyph glyph, int32_t x, int32_t y) {
    switch(glyph) {
    case ScoutGlyphScan: // field rings
        canvas_draw_circle(canvas, x + 4, y + 4, 4);
        canvas_draw_circle(canvas, x + 4, y + 4, 2);
        canvas_draw_dot(canvas, x + 4, y + 4);
        break;
    case ScoutGlyphGuide: // open book
        canvas_draw_frame(canvas, x, y + 1, 9, 7);
        canvas_draw_line(canvas, x + 4, y + 1, x + 4, y + 7);
        canvas_draw_line(canvas, x + 1, y + 3, x + 2, y + 3);
        canvas_draw_line(canvas, x + 6, y + 3, x + 7, y + 3);
        canvas_draw_line(canvas, x + 1, y + 5, x + 2, y + 5);
        canvas_draw_line(canvas, x + 6, y + 5, x + 7, y + 5);
        break;
    case ScoutGlyphInfo:
        canvas_draw_circle(canvas, x + 4, y + 4, 4);
        canvas_draw_dot(canvas, x + 4, y + 2);
        canvas_draw_line(canvas, x + 4, y + 4, x + 4, y + 6);
        break;
    case ScoutGlyphCheck: // two pixels thick so it reads on an inverted row too
        canvas_draw_line(canvas, x, y + 4, x + 3, y + 7);
        canvas_draw_line(canvas, x, y + 5, x + 3, y + 8);
        canvas_draw_line(canvas, x + 3, y + 7, x + 8, y + 2);
        canvas_draw_line(canvas, x + 3, y + 8, x + 8, y + 3);
        break;
    case ScoutGlyphDash:
        canvas_draw_line(canvas, x + 2, y + 5, x + 6, y + 5);
        break;
    case ScoutGlyphList:
        for(int32_t row = 0; row < 3; row++) {
            canvas_draw_dot(canvas, x, y + 2 + row * 3);
            canvas_draw_line(canvas, x + 2, y + 2 + row * 3, x + 8, y + 2 + row * 3);
        }
        break;
    case ScoutGlyphTag: // key fob with its ring hole
        canvas_draw_rframe(canvas, x, y + 1, 9, 7, 2);
        canvas_draw_circle(canvas, x + 2, y + 4, 1);
        break;
    case ScoutGlyphFolder: // tab on the top left
        canvas_draw_line(canvas, x, y + 1, x + 3, y + 1);
        canvas_draw_frame(canvas, x, y + 2, 9, 6);
        break;
    case ScoutGlyphCross: // two pixels thick, like the check
        canvas_draw_line(canvas, x + 1, y + 1, x + 7, y + 7);
        canvas_draw_line(canvas, x + 2, y + 1, x + 8, y + 7);
        canvas_draw_line(canvas, x + 7, y + 1, x + 1, y + 7);
        canvas_draw_line(canvas, x + 8, y + 1, x + 2, y + 7);
        break;
    case ScoutGlyphLock: // padlock, its keyhole left open
        canvas_draw_line(canvas, x + 3, y, x + 5, y);
        canvas_draw_line(canvas, x + 2, y + 1, x + 2, y + 3);
        canvas_draw_line(canvas, x + 6, y + 1, x + 6, y + 3);
        canvas_draw_box(canvas, x + 1, y + 4, 7, 2);
        canvas_draw_box(canvas, x + 1, y + 6, 3, 2);
        canvas_draw_box(canvas, x + 5, y + 6, 3, 2);
        canvas_draw_line(canvas, x + 1, y + 8, x + 7, y + 8);
        break;
    case ScoutGlyphNone:
    default:
        break;
    }
}
