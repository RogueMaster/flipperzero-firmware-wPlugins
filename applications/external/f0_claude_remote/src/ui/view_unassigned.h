#pragma once

#include <gui/canvas.h>
#include <stdint.h>

#include "../core/unassigned_look.h"
#include "view_rectangle.h"

typedef struct {
    ViewRectangle area;
    int32_t sum_min;
    int32_t sum_max;
    /* The middle cells, two across an even length, the cross's arms grow from. */
    ViewRectangle cross;
} ViewUnassignedHalf;

/* A half with every x + y inside, its cross at its middle. */
ViewUnassignedHalf view_unassigned_half(const ViewRectangle* area);

void view_unassigned_draw(Canvas* canvas, const ViewUnassignedHalf* half, UnassignedLook look);
