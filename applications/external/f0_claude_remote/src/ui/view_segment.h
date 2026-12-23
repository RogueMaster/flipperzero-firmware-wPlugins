#pragma once

#include <gui/canvas.h>

#include "view_point.h"

typedef struct {
    ViewPoint start;
    ViewPoint end;
} ViewSegment;

ViewSegment view_segment_moved(const ViewSegment* segment, ViewPoint by);

void view_segment_draw(Canvas* canvas, const ViewSegment* segment);
