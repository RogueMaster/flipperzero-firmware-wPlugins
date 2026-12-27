#include "view_ok_button.h"

#include <f0_claude_remote_icons.h>

#include "../core/button.h"
#include "../core/layout_cell.h"
#include "view_mark.h"
#include "view_point.h"
#include "view_rectangle.h"
#include "view_segment.h"
#include "view_unassigned.h"

static const struct {
    ViewRectangle face;
    /* OK's middle lies on the diagonal, so each half has a middle of its own, where its cross or
     * its mark stands. */
    ViewPoint middles[LayoutGestureMAX];
    /* x + y along the diagonal, the hold's last column in each row. */
    int32_t diagonal;
    /* The dots stay 2 px clear of the diagonal's line. */
    int32_t dots_gap;
} view_ok_button = {
    .face = {.x = 47, .y = 29, .width = 28, .height = 19},
    .middles =
        {
            [LayoutGestureTap] = {.x = 68, .y = 42},
            [LayoutGestureHold] = {.x = 53, .y = 36},
        },
    .diagonal = 101,
    .dots_gap = 3,
};

/* OK's hold has the room for the large microphone, which overflows a plate. */
static const Icon* view_ok_button_mark_icon(LayoutGesture gesture, LayoutMark mark) {
    if(gesture == LayoutGestureHold && mark == LayoutMarkVoice) {
        return &I_microphone_9x13;
    }

    return view_mark_icon(mark);
}

/* The canvas fills no triangle, so both halves of the diagonal go row by row. */
static void view_ok_button_draw_half(Canvas* canvas, LayoutGesture gesture, Color color) {
    int32_t last_row = view_rectangle_last_row(&view_ok_button.face);
    int32_t last_column = view_rectangle_last_column(&view_ok_button.face);

    canvas_set_color(canvas, color);

    for(int32_t y = view_ok_button.face.y; y <= last_row; y++) {
        if(gesture == LayoutGestureHold) {
            canvas_draw_line(canvas, view_ok_button.face.x, y, view_ok_button.diagonal - y, y);
        } else {
            canvas_draw_line(canvas, view_ok_button.diagonal + 1 - y, y, last_column, y);
        }
    }

    canvas_set_color(canvas, ColorBlack);
}

static void
    view_ok_button_draw_unassigned(Canvas* canvas, LayoutGesture gesture, UnassignedLook look) {
    ViewUnassignedHalf half = view_unassigned_half(&view_ok_button.face);

    const ViewPoint* middle = &view_ok_button.middles[gesture];
    half.cross = (ViewRectangle){.x = middle->x, .y = middle->y, .width = 1, .height = 1};

    if(gesture == LayoutGestureHold) {
        half.sum_max = view_ok_button.diagonal - view_ok_button.dots_gap;
    } else {
        half.sum_min = view_ok_button.diagonal + view_ok_button.dots_gap;
    }

    view_unassigned_draw(canvas, &half, look);
}

static void view_ok_button_draw_mark(
    Canvas* canvas,
    const Layout* layout,
    LayoutGesture gesture,
    Color color) {
    const Icon* mark =
        view_ok_button_mark_icon(gesture, layout->cells[ButtonOk][gesture].label.mark);

    if(mark == NULL) {
        return;
    }

    const ViewPoint* middle = &view_ok_button.middles[gesture];

    canvas_set_color(canvas, color);
    canvas_draw_icon(
        canvas, middle->x - icon_get_width(mark) / 2, middle->y - icon_get_height(mark) / 2, mark);
    canvas_set_color(canvas, ColorBlack);
}

void view_ok_button_draw(
    Canvas* canvas,
    const Layout* layout,
    const LayoutCell* flash,
    UnassignedLook look) {
    ViewRectangle outline = view_rectangle_around(&view_ok_button.face);
    view_rectangle_draw_outline(canvas, &outline);

    int32_t last_row = view_rectangle_last_row(&view_ok_button.face);
    ViewSegment diagonal = {
        .start = {.x = view_ok_button.diagonal - view_ok_button.face.y, .y = view_ok_button.face.y},
        .end = {.x = view_ok_button.diagonal - last_row, .y = last_row},
    };

    /* Drawn whatever the hold: an assigned hold's rows cover it. */
    view_segment_draw(canvas, &diagonal);

    if(layout_cell_assigned(&layout->cells[ButtonOk][LayoutGestureHold])) {
        view_ok_button_draw_half(canvas, LayoutGestureHold, ColorBlack);
    }

    view_ok_button_draw_mark(canvas, layout, LayoutGestureHold, ColorWhite);
    view_ok_button_draw_mark(canvas, layout, LayoutGestureTap, ColorBlack);

    for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
        if(!layout_cell_assigned(&layout->cells[ButtonOk][gesture])) {
            view_ok_button_draw_unassigned(canvas, gesture, look);
        }

        if(&layout->cells[ButtonOk][gesture] == flash) {
            view_ok_button_draw_half(canvas, gesture, ColorXOR);
        }
    }
}
