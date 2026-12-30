#pragma once

#include <gui/canvas.h>
#include <stdbool.h>
#include <stdint.h>

/* Edit mode jiggle: distance in pixels (0 disables it) and time per step.
 * Nav buttons are 2px apart, so they touch at 2 and overlap above it. */
#define UI_JIGGLE_AMOUNT    1
#define UI_JIGGLE_PERIOD_MS 120

typedef struct {
    int32_t x;
    int32_t y;
} UiOffset;

/* Current jiggle offset. Buttons with different phases move out of step. */
UiOffset ui_jiggle_offset(uint32_t phase);

void ui_draw_rbutton_bg(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    bool selected,
    bool pressed);

void ui_draw_chevron_button(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    bool point_up,
    bool selected,
    bool pressed);

void ui_draw_power_icon(Canvas* canvas, int32_t cx, int32_t cy, bool selected);
void ui_draw_mute_icon(Canvas* canvas, int32_t cx, int32_t cy, bool selected);
void ui_draw_arrow_icon(Canvas* canvas, int32_t cx, int32_t cy, char dir);
void ui_draw_plus_icon(Canvas* canvas, int32_t cx, int32_t cy);
void ui_draw_minus_icon(Canvas* canvas, int32_t cx, int32_t cy);
void ui_draw_hamburger_icon(Canvas* canvas, int32_t cx, int32_t cy);
void ui_draw_return_icon(Canvas* canvas, int32_t cx, int32_t cy);
void ui_draw_source_icon(Canvas* canvas, int32_t cx, int32_t cy);
void ui_draw_unassigned_dot(Canvas* canvas, int32_t x, int32_t y, bool selected);

void ui_draw_tiny_str_centered(Canvas* canvas, int32_t cx, int32_t y, const char* str);
void ui_draw_tiny_str_left(Canvas* canvas, int32_t x, int32_t y, const char* str);
