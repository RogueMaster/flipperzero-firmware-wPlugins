#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct Canvas Canvas;
typedef enum { FontPrimary, FontSecondary } Font;
void canvas_clear(Canvas* canvas);
void canvas_set_font(Canvas* canvas, Font font);
void canvas_draw_str(Canvas* canvas, int32_t x, int32_t y, const char* text);
void canvas_draw_frame(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height);
void canvas_draw_box(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height);
