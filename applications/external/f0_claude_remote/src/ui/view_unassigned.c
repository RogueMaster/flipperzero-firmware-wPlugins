#include "view_unassigned.h"

#include <stdbool.h>

#include "view_segment.h"

/* A row is shifted every second time, so a motif and the next row's span its width and the shift. */
typedef struct {
    size_t column_step;
    size_t row_step;
    size_t row_shift;
    size_t motif_width;
    size_t motif_height;
    ViewSegment even;
    ViewSegment odd;
} ViewUnassignedLattice;

typedef void (*ViewUnassignedLookDraw)(Canvas* canvas, const ViewUnassignedHalf* half);

static const size_t view_unassigned_inset = 1;

/* A dot every 4 px, rows 2 px apart, every second row shifted by 2. */
static const ViewUnassignedLattice view_unassigned_dots = {
    .column_step = 4,
    .row_step = 2,
    .row_shift = 2,
    .motif_width = 1,
    .motif_height = 1,
    .even = {{0, 0}, {0, 0}},
    .odd = {{0, 0}, {0, 0}},
};

/* 2 px strokes 4 px apart, rows 3 px apart, every second row shifted by 2;
 * `/` where column + row is even, `\` where it is odd. */
static const ViewUnassignedLattice view_unassigned_tread = {
    .column_step = 4,
    .row_step = 3,
    .row_shift = 2,
    .motif_width = 2,
    .motif_height = 2,
    .even = {{0, 1}, {1, 0}},
    .odd = {{0, 0}, {1, 1}},
};

/* A cross 5 by 5 about the half's middle. */
static const struct {
    ViewSegment down;
    ViewSegment up;
    size_t size;
} view_unassigned_cross = {
    .down = {{-2, -2}, {2, 2}},
    .up = {{-2, 2}, {2, -2}},
    .size = 5,
};

static bool view_unassigned_holds_sum(const ViewUnassignedHalf* half, int32_t sum) {
    return sum >= half->sum_min && sum <= half->sum_max;
}

/* Along a stroke x + y runs one way or stands, so its ends inside keep every pixel inside. */
static bool view_unassigned_holds(const ViewUnassignedHalf* half, const ViewSegment* stroke) {
    return view_unassigned_holds_sum(half, stroke->start.x + stroke->start.y) &&
           view_unassigned_holds_sum(half, stroke->end.x + stroke->end.y);
}

static bool view_unassigned_fits(const ViewUnassignedHalf* half, size_t width, size_t height) {
    return half->area.width >= width + 2 * view_unassigned_inset &&
           half->area.height >= height + 2 * view_unassigned_inset;
}

static size_t view_unassigned_count(size_t length, size_t motif, size_t step) {
    return (length - motif) / step + 1;
}

static size_t view_unassigned_spare(size_t length, size_t count, size_t motif, size_t step) {
    return (length - ((count - 1) * step + motif)) / 2;
}

static void view_unassigned_walk(
    Canvas* canvas,
    const ViewUnassignedHalf* half,
    const ViewUnassignedLattice* lattice) {
    size_t span = lattice->motif_width + lattice->row_shift;

    if(!view_unassigned_fits(half, span, lattice->motif_height)) {
        return;
    }

    size_t width = half->area.width - 2 * view_unassigned_inset;
    size_t height = half->area.height - 2 * view_unassigned_inset;
    size_t columns = view_unassigned_count(width, span, lattice->column_step);
    size_t rows = view_unassigned_count(height, lattice->motif_height, lattice->row_step);
    size_t left =
        view_unassigned_inset + view_unassigned_spare(width, columns, span, lattice->column_step);
    size_t top = view_unassigned_inset +
                 view_unassigned_spare(height, rows, lattice->motif_height, lattice->row_step);

    for(size_t row = 0; row < rows; row++) {
        size_t down = top + row * lattice->row_step;
        size_t shift = row % 2 == 1 ? lattice->row_shift : 0;

        for(size_t column = 0; column < columns; column++) {
            size_t across = left + shift + column * lattice->column_step;
            const ViewSegment* motif = (column + row) % 2 == 0 ? &lattice->even : &lattice->odd;
            ViewSegment stroke =
                view_segment_moved(motif, view_rectangle_point(&half->area, across, down));

            if(view_unassigned_holds(half, &stroke)) {
                view_segment_draw(canvas, &stroke);
            }
        }
    }
}

static void view_unassigned_draw_dots(Canvas* canvas, const ViewUnassignedHalf* half) {
    view_unassigned_walk(canvas, half, &view_unassigned_dots);
}

static void view_unassigned_draw_tread(Canvas* canvas, const ViewUnassignedHalf* half) {
    view_unassigned_walk(canvas, half, &view_unassigned_tread);
}

static void view_unassigned_draw_cross(Canvas* canvas, const ViewUnassignedHalf* half) {
    ViewSegment down = view_segment_moved(&view_unassigned_cross.down, half->cross);
    ViewSegment up = view_segment_moved(&view_unassigned_cross.up, half->cross);

    if(!view_unassigned_fits(half, view_unassigned_cross.size, view_unassigned_cross.size) ||
       !view_unassigned_holds(half, &down) || !view_unassigned_holds(half, &up)) {
        return;
    }

    view_segment_draw(canvas, &down);
    view_segment_draw(canvas, &up);
}

static const ViewUnassignedLookDraw view_unassigned_looks[UnassignedLookMAX] = {
    [UnassignedLookDots] = view_unassigned_draw_dots,
    [UnassignedLookTread] = view_unassigned_draw_tread,
    [UnassignedLookCross] = view_unassigned_draw_cross,
};

ViewUnassignedHalf view_unassigned_half(const ViewRectangle* area) {
    /* The middle of the cells inside the inset too, which takes as much from either side. */
    return (ViewUnassignedHalf){
        .area = *area,
        .sum_min = INT32_MIN,
        .sum_max = INT32_MAX,
        .cross = view_rectangle_middle(area),
    };
}

void view_unassigned_draw(Canvas* canvas, const ViewUnassignedHalf* half, UnassignedLook look) {
    view_unassigned_looks[look](canvas, half);
}
