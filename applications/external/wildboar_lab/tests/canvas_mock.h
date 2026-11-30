#pragma once

#include <stddef.h>
#include <stdint.h>

#define FuriWaitForever UINT32_MAX

typedef struct {
    int unused;
} Canvas;
enum {
    FontPrimary,
    FontSecondary,
    AlignRight,
    AlignBottom
};

#define COUNT_OF(items)         (sizeof(items) / sizeof((items)[0]))
#define CLAMP(value, high, low) ((value) > (high) ? (high) : ((value) < (low) ? (low) : (value)))

static inline void canvas_set_font(Canvas* canvas, int font) {
    (void)canvas;
    (void)font;
}

static inline void canvas_draw_str(Canvas* canvas, int x, int y, const char* text) {
    (void)canvas;
    (void)x;
    (void)y;
    (void)text;
}

static inline void canvas_draw_str_aligned(
    Canvas* canvas,
    int x,
    int y,
    int horizontal,
    int vertical,
    const char* text) {
    (void)horizontal;
    (void)vertical;
    canvas_draw_str(canvas, x, y, text);
}

static inline void canvas_draw_line(Canvas* canvas, int x, int y, int end_x, int end_y) {
    (void)canvas;
    (void)x;
    (void)y;
    (void)end_x;
    (void)end_y;
}

static inline void canvas_draw_frame(Canvas* canvas, int x, int y, int width, int height) {
    canvas_draw_line(canvas, x, y, width, height);
}

static inline void canvas_draw_box(Canvas* canvas, int x, int y, int width, int height) {
    canvas_draw_line(canvas, x, y, width, height);
}
