#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct Canvas Canvas;
typedef enum {
    ColorWhite,
    ColorBlack,
    ColorXOR
} Color;
typedef enum {
    FontPrimary,
    FontSecondary
} Font;
size_t canvas_width(const Canvas*);
size_t canvas_height(const Canvas*);
void canvas_set_font(Canvas*, Font);
uint16_t canvas_string_width(Canvas*, const char*);
void canvas_set_color(Canvas*, Color);
void canvas_draw_box(Canvas*, int32_t, int32_t, size_t, size_t);
void canvas_draw_line(Canvas*, int32_t, int32_t, int32_t, int32_t);
void canvas_draw_xbm(Canvas*, int32_t, int32_t, size_t, size_t, const uint8_t*);
void canvas_draw_str(Canvas*, int32_t, int32_t, const char*);
