#pragma once

#include <gui/canvas.h>

#include "view_point.h"

typedef struct {
    ViewPoint start;
    ViewPoint end;
} ViewSegment;

void view_segment_draw(Canvas* canvas, const ViewSegment* segment);
