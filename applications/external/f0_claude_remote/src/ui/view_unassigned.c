#include "view_unassigned.h"

typedef void (*ViewUnassignedLookDraw)(Canvas* canvas, const ViewUnassignedHalf* half);

/* A dot every 4 px, rows 2 px apart, every second row shifted by 2, so a dot and the next row's
 * span 3. */
static const struct {
    size_t column_step;
    size_t row_step;
    size_t row_shift;
    size_t span;
} view_unassigned_dots = {
    .column_step = 4,
    .row_step = 2,
    .row_shift = 2,
    .span = 3,
};

static const int32_t view_unassigned_stroke_step = 4;

/* The middle and 2 px of arms on each side. */
static const size_t view_unassigned_cross_reach = 3;

static void
    view_unassigned_draw_dot(Canvas* canvas, const ViewUnassignedHalf* half, int32_t x, int32_t y) {
    if(x + y >= half->sum_min && x + y <= half->sum_max) {
        canvas_draw_dot(canvas, x, y);
    }
}

static size_t view_unassigned_count(size_t length, size_t motif, size_t step) {
    return (length - motif) / step + 1;
}

static size_t view_unassigned_spare(size_t length, size_t count, size_t motif, size_t step) {
    return (length - ((count - 1) * step + motif)) / 2;
}

static void view_unassigned_draw_dots(Canvas* canvas, const ViewUnassignedHalf* half) {
    ViewRectangle inside = view_rectangle_inside(&half->area);
    size_t span = view_unassigned_dots.span;
    size_t column_step = view_unassigned_dots.column_step;
    size_t row_step = view_unassigned_dots.row_step;

    size_t columns = view_unassigned_count(inside.width, span, column_step);
    size_t rows = view_unassigned_count(inside.height, 1, row_step);
    size_t left = view_unassigned_spare(inside.width, columns, span, column_step);
    size_t top = view_unassigned_spare(inside.height, rows, 1, row_step);

    for(size_t row = 0; row < rows; row++) {
        size_t shift = row % 2 == 1 ? view_unassigned_dots.row_shift : 0;

        for(size_t column = 0; column < columns; column++) {
            ViewPoint dot = view_rectangle_point(
                &inside, left + shift + column * column_step, top + row * row_step);
            view_unassigned_draw_dot(canvas, half, dot.x, dot.y);
        }
    }
}

/* `\` strokes, one of them through the middle, so they cross OK's diagonal. */
static void view_unassigned_draw_tread(Canvas* canvas, const ViewUnassignedHalf* half) {
    ViewRectangle inside = view_rectangle_inside(&half->area);
    ViewPoint middle = view_rectangle_middle(&half->area);
    int32_t last_column = view_rectangle_last_column(&inside);
    int32_t last_row = view_rectangle_last_row(&inside);

    for(int32_t y = inside.y; y <= last_row; y++) {
        for(int32_t x = inside.x; x <= last_column; x++) {
            if(((x - middle.x) - (y - middle.y)) % view_unassigned_stroke_step == 0) {
                view_unassigned_draw_dot(canvas, half, x, y);
            }
        }
    }
}

static void view_unassigned_draw_cross(Canvas* canvas, const ViewUnassignedHalf* half) {
    ViewRectangle corners = half->cross;

    for(size_t i = 0; i < view_unassigned_cross_reach; i++) {
        int32_t last_column = view_rectangle_last_column(&corners);
        int32_t last_row = view_rectangle_last_row(&corners);

        view_unassigned_draw_dot(canvas, half, corners.x, corners.y);
        view_unassigned_draw_dot(canvas, half, last_column, corners.y);
        view_unassigned_draw_dot(canvas, half, corners.x, last_row);
        view_unassigned_draw_dot(canvas, half, last_column, last_row);

        corners = view_rectangle_around(&corners);
    }
}

static const ViewUnassignedLookDraw view_unassigned_looks[UnassignedLookMAX] = {
    [UnassignedLookDots] = view_unassigned_draw_dots,
    [UnassignedLookTread] = view_unassigned_draw_tread,
    [UnassignedLookCross] = view_unassigned_draw_cross,
};

ViewUnassignedHalf view_unassigned_half(const ViewRectangle* area) {
    ViewPoint middle = view_rectangle_middle(area);

    return (ViewUnassignedHalf){
        .area = *area,
        .sum_min = INT32_MIN,
        .sum_max = INT32_MAX,
        .cross =
            {
                .x = middle.x,
                .y = middle.y,
                .width = 2 - area->width % 2,
                .height = 2 - area->height % 2,
            },
    };
}

void view_unassigned_draw(Canvas* canvas, const ViewUnassignedHalf* half, UnassignedLook look) {
    view_unassigned_looks[look](canvas, half);
}
