#pragma once

#include <assert.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define FuriWaitForever UINT32_MAX

typedef struct {
    const char* expected;
    bool found;
} Canvas;
enum {
    FontPrimary,
    FontSecondary,
    AlignCenter,
    AlignRight,
    AlignBottom,
    ColorWhite,
    ColorBlack
};

#define COUNT_OF(items)         (sizeof(items) / sizeof((items)[0]))
#define CLAMP(value, high, low) ((value) > (high) ? (high) : ((value) < (low) ? (low) : (value)))

static inline void canvas_set_font(Canvas* canvas, int font) {
    (void)canvas;
    (void)font;
}

static inline void canvas_draw_str(Canvas* canvas, int x, int y, const char* text) {
    assert(x >= 0 && x < 128 && y >= 0 && y < 64 && text);
    if(canvas && canvas->expected && !strcmp(canvas->expected, text)) canvas->found = true;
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
    assert(x >= 0 && x < 128 && y >= 0 && y < 64);
    assert(end_x >= 0 && end_x < 128 && end_y >= 0 && end_y < 64);
}

static inline void canvas_draw_frame(Canvas* canvas, int x, int y, int width, int height) {
    canvas_draw_line(canvas, x, y, x + width - 1, y + height - 1);
}

static inline void canvas_draw_box(Canvas* canvas, int x, int y, int width, int height) {
    canvas_draw_line(canvas, x, y, x + width - 1, y + height - 1);
}

static inline void canvas_draw_rbox(Canvas* c, int x, int y, int w, int h, int r) {
    (void)r;
    canvas_draw_box(c, x, y, w, h);
}

static inline void canvas_draw_rframe(Canvas* c, int x, int y, int w, int h, int r) {
    (void)r;
    canvas_draw_frame(c, x, y, w, h);
}

static inline void canvas_clear(Canvas* canvas) {
    canvas->found = false;
}

static inline void canvas_set_color(Canvas* canvas, int color) {
    (void)canvas;
    (void)color;
}

static inline unsigned canvas_string_width(Canvas* canvas, const char* text) {
    (void)canvas;
    return 6 * strlen(text);
}
