// the screen: the goodbye note on the way out, the brightness slider on the
// right, the startup tip at the top, and the hint at the bottom.

#include "stay_lit.h"
#include <stay_lit_icons.h>

// the goodbye note. the name and the smiley sit centered in the middle of
// the screen, the author is centered on the bottom line.
static void draw_goodbye(Canvas* canvas) {
    const int32_t mid = (int32_t)canvas_width(canvas) / 2;
    canvas_set_font(canvas, FontSecondary);

    const char* title = "STAY LIT!";
    const int32_t tw = (int32_t)canvas_string_width(canvas, title);
    const int32_t gw = (int32_t)icon_get_width(&I_Smiley_6x8);
    const int32_t gap = 3;
    const int32_t left = mid - (tw + gap + gw) / 2;
    canvas_draw_str(canvas, left, 36, title);
    canvas_draw_icon(canvas, left + tw + gap, 29, &I_Smiley_6x8);

    canvas_draw_str_aligned(canvas, mid, 61, AlignCenter, AlignBottom, "created by pandather");
}

// the brightness slider on the right, a bar and the percent number
static void draw_slider(Canvas* canvas, uint8_t level) {
    const int32_t h = (int32_t)canvas_height(canvas);
    const int32_t bar_h = h - 24;
    const int32_t fill = (bar_h - 1) * level / 100;
    canvas_draw_frame(canvas, 120, 12, 7, bar_h + 1);
    if(fill) canvas_draw_box(canvas, 121, h - 12 - fill, 5, fill);
    char buf[8];
    snprintf(buf, sizeof(buf), "%3u%%", level);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 113, h / 2, AlignRight, AlignCenter, buf);
}

// the startup tip at the top tells you how to hide the hint
static void draw_tip(Canvas* canvas) {
    canvas_set_font(canvas, FontSecondary);
    const uint16_t hw = canvas_string_width(canvas, "hold");
    const uint16_t iw = icon_get_width(&I_ButtonCenter_7x7);
    const uint16_t tw = canvas_string_width(canvas, "to toggle UI");
    const int32_t x = ((int32_t)canvas_width(canvas) - (int32_t)(hw + 4 + iw + 3 + tw)) / 2;
    canvas_draw_str(canvas, x, 7, "hold");
    canvas_draw_icon(canvas, x + hw + 4, 1, &I_ButtonCenter_7x7);
    canvas_draw_str(canvas, x + hw + 4 + iw + 3, 7, "to toggle UI");
}

// the hint at the bottom. the center button sits on the far left in
// parentheses with on/off after it, the arrow keys on the far right in
// parentheses with brightness after them.
static void draw_hint(Canvas* canvas, bool on) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t y = (int32_t)canvas_height(canvas) - 8;
    const uint16_t pw = canvas_string_width(canvas, "(");
    const uint16_t cw = icon_get_width(&I_ButtonCenter_7x7);
    const uint16_t uw = icon_get_width(&I_ButtonUp_7x4);
    const uint16_t dw = icon_get_width(&I_ButtonDown_7x4);

    // far left: the center button wrapped in parentheses, then on/off
    int32_t lx = pw + 1;
    canvas_draw_str(canvas, 0, y + 6, "(");
    canvas_draw_icon(canvas, lx, y - 1, &I_ButtonCenter_7x7);
    lx += cw + 1;
    canvas_draw_str(canvas, lx, y + 6, ") on/off");

    // far right: the arrow keys wrapped in parentheses, then brightness,
    // measured so nothing runs off screen. with the light off they do nothing
    // so the hint goes away.
    if(!on) return;
    const uint16_t bw = canvas_string_width(canvas, "brightness");
    const int32_t rx = (int32_t)canvas_width(canvas) - (bw + pw * 2 + uw + dw + 10);
    canvas_draw_str(canvas, rx, y + 6, "(");
    canvas_draw_icon(canvas, rx + pw + 2, y + 1, &I_ButtonUp_7x4);
    canvas_draw_icon(canvas, rx + pw + uw + 4, y + 1, &I_ButtonDown_7x4);
    canvas_draw_str(canvas, rx + pw + uw + dw + 6, y + 6, ")");
    canvas_draw_str(canvas, rx + pw * 2 + uw + dw + 8, y + 6, "brightness");
}

void stay_lit_draw(Canvas* canvas, void* ctx) {
    StayLit* app = ctx;
    const uint32_t tick = furi_get_tick();
    canvas_clear(canvas);

    if(app->leaving) {
        draw_goodbye(canvas);
        return;
    }

    app->slider_drawn = app->on && tick < app->slider_until;
    if(app->slider_drawn) draw_slider(canvas, app->level);

    app->tip_drawn = tick < app->tip_until;
    if(app->tip_drawn) draw_tip(canvas);

    if(!app->hint_hidden) draw_hint(canvas, app->on);
}
