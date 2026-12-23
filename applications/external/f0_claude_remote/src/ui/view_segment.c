#include "view_segment.h"

ViewSegment view_segment_moved(const ViewSegment* segment, ViewPoint by) {
    return (ViewSegment){
        .start = {.x = segment->start.x + by.x, .y = segment->start.y + by.y},
        .end = {.x = segment->end.x + by.x, .y = segment->end.y + by.y},
    };
}

void view_segment_draw(Canvas* canvas, const ViewSegment* segment) {
    canvas_draw_line(canvas, segment->start.x, segment->start.y, segment->end.x, segment->end.y);
}
