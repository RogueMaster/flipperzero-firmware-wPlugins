#pragma once

// SPDX-License-Identifier: MIT
#include <gui/canvas.h>
#include <stdint.h>

// Directional and OK button symbols; coordinates in pixels.
void entech_draw_left(Canvas* canvas, int32_t x, int32_t cy);
void entech_draw_right(Canvas* canvas, int32_t x, int32_t cy);
void entech_draw_up(Canvas* canvas, int32_t cx, int32_t cy);
void entech_draw_down(Canvas* canvas, int32_t cx, int32_t cy);
void entech_draw_ok(Canvas* canvas, int32_t cx, int32_t cy);
void entech_draw_hold(Canvas* canvas, int32_t cx, int32_t cy);
void entech_draw_double(Canvas* canvas, int32_t cx, int32_t cy);
void entech_hint_ok(Canvas* canvas, int32_t x, int32_t baseline, const char* label);
void entech_hint_hold(Canvas* canvas, int32_t x, int32_t baseline, const char* label);

void entech_hint_double(Canvas* canvas, int32_t x, int32_t baseline, const char* label);

// Standard footer for a fullscreen 128 x 64 canvas.
void entech_menu_footer(Canvas* canvas);
