#include "view_plate.h"

#include "view_rectangle.h"
#include "view_unassigned.h"

static const struct {
    int32_t fill_top;
    size_t height;
    size_t fill_height;
} view_plate_rows = {
    .fill_top = 1,
    .height = 11,
    .fill_height = 9,
};

static ViewRectangle view_plate_area(const ViewPlate* plate) {
    return (ViewRectangle){
        .x = plate->x,
        .y = plate->y,
        .width = plate->width,
        .height = view_plate_rows.height,
    };
}

/* Stops short of the outline's rows, where it would square the plate's corners. */
static ViewRectangle view_plate_fill_area(const ViewPlate* plate) {
    return (ViewRectangle){
        .x = plate->x,
        .y = plate->y + view_plate_rows.fill_top,
        .width = plate->width,
        .height = view_plate_rows.fill_height,
    };
}

static ViewPlate view_plate_narrowed(const ViewPlate* plate, size_t width) {
    return (ViewPlate){.x = plate->x, .y = plate->y, .width = width};
}

void view_plate_draw_white_str(Canvas* canvas, const ViewPoint* point, const char* str) {
    canvas_set_color(canvas, ColorWhite);
    view_point_draw_str(canvas, point, str);
    canvas_set_color(canvas, ColorBlack);
}

void view_plate_draw_white_icon(Canvas* canvas, const ViewPoint* point, const Icon* icon) {
    canvas_set_color(canvas, ColorWhite);
    view_point_draw_icon(canvas, point, icon);
    canvas_set_color(canvas, ColorBlack);
}

void view_plate_draw_outline(Canvas* canvas, const ViewPlate* plate) {
    ViewRectangle outline = view_plate_area(plate);
    view_rectangle_draw_outline(canvas, &outline);
}

void view_plate_draw_solid(Canvas* canvas, const ViewPlate* plate) {
    ViewRectangle solid = view_plate_area(plate);
    view_rectangle_draw_rbox(canvas, &solid);
}

/* Clears first: the recess runs under the plates that lie on it. */
void view_plate_draw_cleared_outline(Canvas* canvas, const ViewPlate* plate) {
    ViewRectangle outline = view_plate_area(plate);

    canvas_set_color(canvas, ColorWhite);
    view_rectangle_draw_box(canvas, &outline);
    canvas_set_color(canvas, ColorBlack);
    view_rectangle_draw_outline(canvas, &outline);
}

void view_plate_draw_fill(Canvas* canvas, const ViewPlate* plate) {
    ViewRectangle fill = view_plate_fill_area(plate);
    view_rectangle_draw_box(canvas, &fill);
}

void view_plate_draw_split(Canvas* canvas, const ViewPlate* plate, size_t hold_width) {
    ViewPlate hold = view_plate_narrowed(plate, hold_width);

    view_plate_draw_cleared_outline(canvas, plate);
    view_plate_draw_fill(canvas, &hold);
}

/* An odd gap leaves its spare pixel below. */
void view_plate_draw_lone_mark(Canvas* canvas, const ViewPoint* point, const Icon* mark) {
    int32_t down = ((int32_t)view_plate_rows.fill_height - icon_get_height(mark)) / 2;
    canvas_draw_icon(canvas, point->x, point->y + view_plate_rows.fill_top + down, mark);
}

void view_plate_draw_unassigned(Canvas* canvas, const ViewPlate* plate, UnassignedLook look) {
    ViewRectangle fill = view_plate_fill_area(plate);
    ViewUnassignedHalf half = view_unassigned_half(&fill);
    view_unassigned_draw(canvas, &half, look);
}
