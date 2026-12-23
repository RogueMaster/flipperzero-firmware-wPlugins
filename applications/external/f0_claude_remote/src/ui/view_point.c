#include "view_point.h"

ViewPoint view_point_moved(const ViewPoint* point, ViewPoint by) {
    return (ViewPoint){.x = point->x + by.x, .y = point->y + by.y};
}

void view_point_draw_icon(Canvas* canvas, const ViewPoint* point, const Icon* icon) {
    canvas_draw_icon(canvas, point->x, point->y, icon);
}

void view_point_draw_str(Canvas* canvas, const ViewPoint* point, const char* str) {
    canvas_draw_str(canvas, point->x, point->y, str);
}

void view_point_draw_str_centered(Canvas* canvas, const ViewPoint* point, const char* str) {
    canvas_draw_str_aligned(canvas, point->x, point->y, AlignCenter, AlignBottom, str);
}
