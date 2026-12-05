#include "entech_ui.h"

// SPDX-License-Identifier: MIT
// Symbol geometry adapted from Enlighten Tech A/C Master.

void entech_draw_left(Canvas* canvas, int32_t x, int32_t cy) {
    canvas_draw_line(canvas, x + 4, cy, x, cy);
    canvas_draw_line(canvas, x, cy, x + 2, cy - 2);
    canvas_draw_line(canvas, x, cy, x + 2, cy + 2);
}

void entech_draw_right(Canvas* canvas, int32_t x, int32_t cy) {
    canvas_draw_line(canvas, x, cy, x + 4, cy);
    canvas_draw_line(canvas, x + 4, cy, x + 2, cy - 2);
    canvas_draw_line(canvas, x + 4, cy, x + 2, cy + 2);
}

void entech_draw_up(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_line(canvas, cx, cy + 2, cx, cy - 2);
    canvas_draw_line(canvas, cx, cy - 2, cx - 2, cy);
    canvas_draw_line(canvas, cx, cy - 2, cx + 2, cy);
}

void entech_draw_down(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_line(canvas, cx, cy - 2, cx, cy + 2);
    canvas_draw_line(canvas, cx, cy + 2, cx - 2, cy);
    canvas_draw_line(canvas, cx, cy + 2, cx + 2, cy);
}

void entech_draw_ok(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_disc(canvas, cx, cy, 2);
}

void entech_draw_hold(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_circle(canvas, cx, cy, 3);
    canvas_draw_disc(canvas, cx, cy, 1);
}

void entech_draw_double(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_draw_disc(canvas, cx, cy, 2);
    canvas_draw_disc(canvas, cx + 6, cy, 2);
}

void entech_hint_ok(Canvas* canvas, int32_t x, int32_t baseline, const char* label) {
    entech_draw_ok(canvas, x + 2, baseline - 4);
    canvas_draw_str(canvas, x + 8, baseline, label);
}

void entech_hint_hold(Canvas* canvas, int32_t x, int32_t baseline, const char* label) {
    entech_draw_hold(canvas, x + 3, baseline - 4);
    canvas_draw_str(canvas, x + 10, baseline, label);
}

void entech_hint_double(Canvas* canvas, int32_t x, int32_t baseline, const char* label) {
    entech_draw_double(canvas, x + 2, baseline - 4);
    canvas_draw_str(canvas, x + 14, baseline, label);
}

void entech_menu_footer(Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    entech_draw_up(canvas, 7, 59);
    entech_draw_down(canvas, 14, 59);
    canvas_draw_str(canvas, 18, 63, "MOVE");
    entech_hint_ok(canvas, 55, 63, "SELECT");
    canvas_draw_str(canvas, 102, 63, "BACK");
}
