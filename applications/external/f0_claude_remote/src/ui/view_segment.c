#include "view_segment.h"

void view_segment_draw(Canvas* canvas, const ViewSegment* segment) {
    canvas_draw_line(canvas, segment->start.x, segment->start.y, segment->end.x, segment->end.y);
}
