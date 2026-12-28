/* Host-test shim for <gui/gui.h> and the Canvas API. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct Gui Gui;

typedef enum {
    ColorWhite = 0,
    ColorBlack = 1,
} Color;

typedef struct Canvas Canvas;

void canvas_clear(Canvas* canvas);
void canvas_set_color(Canvas* canvas, Color color);
void canvas_draw_dot(Canvas* canvas, int32_t x, int32_t y);
void canvas_draw_box(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height);
void canvas_draw_frame(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height);
void canvas_draw_xbm(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* data);
