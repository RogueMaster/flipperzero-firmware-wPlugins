#include "view_ring_plate.h"

#include "../core/layout_cell.h"
#include "view_label.h"
#include "view_mark.h"
#include "view_plate.h"
#include "view_point.h"

static const struct {
    int32_t line_top;
    /* A label keeps 2 px clear before it, and 3 after a text or 2 after a mark alone. */
    size_t before;
    size_t text_after;
    size_t mark_after;
} view_ring_plate_label_spacing = {
    .line_top = 2,
    .before = 2,
    .text_after = 3,
    .mark_after = 2,
};

static const Color view_ring_plate_label_colors[LayoutGestureMAX] = {
    [LayoutGestureTap] = ColorBlack,
    [LayoutGestureHold] = ColorWhite,
};

static PlateFitLabel view_ring_plate_fit_label(bool has_mark, bool has_text, size_t width) {
    PlateFitLabel fit = {.width = width};

    if(has_text) {
        fit.before = view_ring_plate_label_spacing.before;
        fit.after = view_ring_plate_label_spacing.text_after;
    } else if(has_mark) {
        fit.before = view_ring_plate_label_spacing.before;
        fit.after = view_ring_plate_label_spacing.mark_after;
    }

    return fit;
}

/* A half wider than the plate's widest is never kept whole, so a text cut there in bytes, no
 * fewer than its pixels, changes no width the core answers (view_fit.c). */
static PlateFitLabel
    view_ring_plate_measure_label(Canvas* canvas, const LayoutCell* cell, size_t most) {
    const LayoutLabel* label = &cell->label;
    size_t width = view_label_width(canvas, label, most);
    PlateFitLabel measured =
        view_ring_plate_fit_label(view_mark_icon(label->mark) != NULL, label->text != NULL, width);
    measured.unassigned = !layout_cell_assigned(cell);

    return measured;
}

static void view_ring_plate_draw_label(
    Canvas* canvas,
    const ViewPlate* half,
    const ViewLabel* cut,
    Color color) {
    bool has_text = !furi_string_empty(cut->text);
    PlateFitLabel fit = view_ring_plate_fit_label(cut->mark != NULL, has_text, cut->width);
    int32_t x = half->x + (int32_t)plate_fit_offset(half->width, &fit);

    if(cut->mark == NULL || has_text) {
        view_label_draw(canvas, x, half->y + view_ring_plate_label_spacing.line_top, cut, color);

        return;
    }

    canvas_set_color(canvas, color);
    view_plate_draw_lone_mark(canvas, &(ViewPoint){.x = x, .y = half->y}, cut->mark);
    canvas_set_color(canvas, ColorBlack);
}

static void view_ring_plate_draw_half(
    Canvas* canvas,
    const ViewPlate* half,
    const LayoutCell* cell,
    Color color,
    UnassignedLook look) {
    if(!layout_cell_assigned(cell)) {
        view_plate_draw_unassigned(canvas, half, look);
    }

    ViewLabel cut = {.text = furi_string_alloc()};
    view_label_cut(
        canvas,
        &cell->label,
        half->width - view_ring_plate_label_spacing.before -
            view_ring_plate_label_spacing.text_after,
        &cut);
    view_ring_plate_draw_label(canvas, half, &cut, color);
    furi_string_free(cut.text);
}

static void view_ring_plate_place_halves(
    const ViewRingPlate* plate,
    const size_t widths[LayoutGestureMAX],
    ViewPlate halves[LayoutGestureMAX]) {
    ViewPlate* tap = &halves[LayoutGestureTap];
    ViewPlate* hold = &halves[LayoutGestureHold];
    tap->y = plate->y;
    hold->y = plate->y;
    tap->width = widths[LayoutGestureTap];
    hold->width = widths[LayoutGestureHold];

    if(plate->edge_left) {
        tap->x = plate->edge + 1;
        hold->x = tap->x + (int32_t)tap->width + 1;
    } else {
        tap->x = plate->edge - (int32_t)tap->width;
        hold->x = tap->x - 1 - (int32_t)hold->width;
    }
}

/* A plate stands three upright lines apart from its halves: the outline's sides, a column before
 * the left half and one after the right, and the fill's edge between the halves. */
void view_ring_plate_draw(
    Canvas* canvas,
    const ViewRingPlate* plate,
    const Layout* layout,
    const LayoutCell* flash,
    UnassignedLook look) {
    const LayoutCell* cells = layout->cells[plate->button];
    bool hold_assigned = layout_cell_assigned(&cells[LayoutGestureHold]);
    size_t most = plate_fit_most(&plate->fit);
    PlateFitLabel measured[LayoutGestureMAX];

    for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
        measured[gesture] = view_ring_plate_measure_label(canvas, &cells[gesture], most);
    }

    size_t widths[LayoutGestureMAX];
    plate_fit(&plate->fit, measured, widths);

    ViewPlate halves[LayoutGestureMAX];
    view_ring_plate_place_halves(plate, widths, halves);

    const ViewPlate* tap = &halves[LayoutGestureTap];
    const ViewPlate* hold = &halves[LayoutGestureHold];
    const ViewPlate* left = plate->edge_left ? tap : hold;
    view_plate_draw_cleared_outline(
        canvas,
        &(ViewPlate){.x = left->x - 1, .y = plate->y, .width = tap->width + hold->width + 3});

    if(hold_assigned) {
        view_plate_draw_fill(
            canvas, &(ViewPlate){.x = hold->x - 1, .y = plate->y, .width = hold->width + 2});
    }

    for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
        const ViewPlate* half = &halves[gesture];
        const LayoutCell* cell = &cells[gesture];
        view_ring_plate_draw_half(canvas, half, cell, view_ring_plate_label_colors[gesture], look);

        if(cell == flash) {
            canvas_set_color(canvas, ColorXOR);
            view_plate_draw_fill(canvas, half);
            canvas_set_color(canvas, ColorBlack);
        }
    }
}
