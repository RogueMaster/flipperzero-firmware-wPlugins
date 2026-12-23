#include "view_rectangle.h"

static const size_t view_rectangle_radius = 2;

ViewRectangle view_rectangle_moved(const ViewRectangle* rectangle, ViewPoint by) {
    return (ViewRectangle){
        .x = rectangle->x + by.x,
        .y = rectangle->y + by.y,
        .width = rectangle->width,
        .height = rectangle->height,
    };
}

ViewRectangle view_rectangle_inside(const ViewRectangle* outline) {
    return (ViewRectangle){
        .x = outline->x + 1,
        .y = outline->y + 1,
        .width = outline->width - 2,
        .height = outline->height - 2,
    };
}

ViewRectangle view_rectangle_around(const ViewRectangle* rectangle) {
    return (ViewRectangle){
        .x = rectangle->x - 1,
        .y = rectangle->y - 1,
        .width = rectangle->width + 2,
        .height = rectangle->height + 2,
    };
}

ViewRectangle view_rectangle_rows(const ViewRectangle* rectangle, size_t first, size_t count) {
    ViewPoint corner = view_rectangle_point(rectangle, 0, first);

    return (ViewRectangle){
        .x = corner.x,
        .y = corner.y,
        .width = rectangle->width,
        .height = count,
    };
}

ViewPoint view_rectangle_point(const ViewRectangle* rectangle, size_t column, size_t row) {
    return (ViewPoint){
        .x = rectangle->x + (int32_t)column,
        .y = rectangle->y + (int32_t)row,
    };
}

ViewPoint view_rectangle_middle(const ViewRectangle* rectangle) {
    return view_rectangle_point(
        rectangle, (rectangle->width - 1) / 2, (rectangle->height - 1) / 2);
}

int32_t view_rectangle_last_column(const ViewRectangle* rectangle) {
    return rectangle->x + (int32_t)rectangle->width - 1;
}

int32_t view_rectangle_last_row(const ViewRectangle* rectangle) {
    return rectangle->y + (int32_t)rectangle->height - 1;
}

void view_rectangle_draw_box(Canvas* canvas, const ViewRectangle* rectangle) {
    canvas_draw_box(canvas, rectangle->x, rectangle->y, rectangle->width, rectangle->height);
}

void view_rectangle_draw_outline(Canvas* canvas, const ViewRectangle* rectangle) {
    canvas_draw_rframe(
        canvas,
        rectangle->x,
        rectangle->y,
        rectangle->width,
        rectangle->height,
        view_rectangle_radius);
}

void view_rectangle_draw_rbox(Canvas* canvas, const ViewRectangle* rectangle) {
    canvas_draw_rbox(
        canvas,
        rectangle->x,
        rectangle->y,
        rectangle->width,
        rectangle->height,
        view_rectangle_radius);
}
