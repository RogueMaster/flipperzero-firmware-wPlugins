#pragma once

#include <gui/canvas.h>
#include <stdint.h>

typedef struct {
    int32_t x;
    int32_t y;
} ViewPoint;

ViewPoint view_point_moved(const ViewPoint* point, ViewPoint by);

void view_point_draw_icon(Canvas* canvas, const ViewPoint* point, const Icon* icon);

void view_point_draw_str(Canvas* canvas, const ViewPoint* point, const char* str);

/* The point is the text's middle column and its bottom row. */
void view_point_draw_str_centered(Canvas* canvas, const ViewPoint* point, const char* str);
