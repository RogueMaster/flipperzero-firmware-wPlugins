#pragma once

#include <gui/canvas.h>
#include <stddef.h>
#include <stdint.h>

#include "view_point.h"

/* x and y in the canvas's own types, so each passes to a draw call uncast. */
typedef struct {
    int32_t x;
    int32_t y;
    size_t width;
    size_t height;
} ViewRectangle;

ViewRectangle view_rectangle_moved(const ViewRectangle* rectangle, ViewPoint by);

ViewRectangle view_rectangle_inside(const ViewRectangle* outline);

ViewRectangle view_rectangle_around(const ViewRectangle* rectangle);

ViewRectangle view_rectangle_rows(const ViewRectangle* rectangle, size_t first, size_t count);

ViewPoint view_rectangle_point(const ViewRectangle* rectangle, size_t column, size_t row);

ViewPoint view_rectangle_middle(const ViewRectangle* rectangle);

int32_t view_rectangle_last_column(const ViewRectangle* rectangle);

int32_t view_rectangle_last_row(const ViewRectangle* rectangle);

void view_rectangle_draw_box(Canvas* canvas, const ViewRectangle* rectangle);

void view_rectangle_draw_outline(Canvas* canvas, const ViewRectangle* rectangle);

void view_rectangle_draw_rbox(Canvas* canvas, const ViewRectangle* rectangle);
