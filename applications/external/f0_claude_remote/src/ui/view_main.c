#include "view_main.h"

#include <f0_claude_remote_icons.h>

#include "../core/plate_fit.h"
#include "view_battery.h"
#include "view_label.h"
#include "view_ok_button.h"
#include "view_plate.h"
#include "view_point.h"
#include "view_ring_plate.h"

static const struct {
    ViewPoint line;
    /* Ends 2 px before the battery, which follows a press as the legend ends (keymap.c). */
    size_t width;
} view_main_sent = {
    .line = {.x = 41, .y = 2},
    .width = 56,
};

static const ViewPoint view_main_recess = {.x = 38, .y = 15};

static const struct {
    ViewPlate plate;
    ViewPoint hold_text;
    ViewPoint tap_text;
    size_t hold_width;
} view_main_legend = {
    .plate = {.x = 74, .y = 0, .width = 53},
    .hold_text = {.x = 77, .y = 9},
    .tap_text = {.x = 106, .y = 9},
    .hold_width = 30,
};

static const struct {
    ViewPlate plate;
    ViewPoint hold_mark;
    ViewPoint hold_text;
    ViewPoint tap_mark;
    size_t hold_width;
} view_main_back = {
    .plate = {.x = 78, .y = 46, .width = 45},
    .hold_mark = {.x = 81, .y = 48},
    .hold_text = {.x = 92, .y = 55},
    .tap_mark = {.x = 113, .y = 48},
    .hold_width = 33,
};

static const PlateFitRange view_main_up_widths[] = {
    {.least = 22, .most = 62},
};

static const PlateFitRange view_main_down_widths[] = {
    {.least = 22, .most = 63},
};

static const PlateFitRange view_main_left_widths[] = {
    {.least = 17, .most = 37},
};

/* Any other right edge meets the recess's diagonal. */
static const PlateFitRange view_main_right_widths[] = {
    {.least = 17, .most = 17},
    {.least = 25, .most = 25},
    {.least = 27, .most = 27},
    {.least = 29, .most = 29},
    {.least = 31, .most = 31},
    {.least = 33, .most = 33},
    {.least = 35, .most = 35},
};

static const ViewRingPlate view_main_up_plate = {
    .key = KeymapKeyUp,
    .y = 14,
    .edge = 67,
    .edge_left = false,
    .fit =
        {
            .widths = view_main_up_widths,
            .width_count = COUNT_OF(view_main_up_widths),
            .least = {[LayoutGestureTap] = 11, [LayoutGestureHold] = 11},
        },
};

static const ViewRingPlate view_main_down_plate = {
    .key = KeymapKeyDown,
    .y = 52,
    .edge = 67,
    .edge_left = false,
    .fit =
        {
            .widths = view_main_down_widths,
            .width_count = COUNT_OF(view_main_down_widths),
            .least = {[LayoutGestureTap] = 11, [LayoutGestureHold] = 11},
        },
};

static const ViewRingPlate view_main_left_plate = {
    .key = KeymapKeyLeft,
    .y = 33,
    .edge = 42,
    .edge_left = false,
    .fit =
        {
            .widths = view_main_left_widths,
            .width_count = COUNT_OF(view_main_left_widths),
            .least = {[LayoutGestureTap] = 8, [LayoutGestureHold] = 9},
        },
};

static const ViewRingPlate view_main_right_plate = {
    .key = KeymapKeyRight,
    .y = 33,
    .edge = 80,
    .edge_left = true,
    .fit =
        {
            .widths = view_main_right_widths,
            .width_count = COUNT_OF(view_main_right_widths),
            .least = {[LayoutGestureTap] = 8, [LayoutGestureHold] = 9},
        },
};

static void view_main_draw_legend(Canvas* canvas) {
    ViewPlate hold = view_plate_narrowed(&view_main_legend.plate, view_main_legend.hold_width);

    view_plate_draw_cleared_outline(canvas, &view_main_legend.plate);
    view_plate_draw_fill(canvas, &hold);
    view_plate_draw_white_str(canvas, &view_main_legend.hold_text, "HOLD");
    view_point_draw_str(canvas, &view_main_legend.tap_text, "TAP");
}

static void view_main_draw_ring(
    Canvas* canvas,
    const Layout* layout,
    const LayoutCell* flash,
    UnassignedLook look) {
    /* Comes first: an icon paints its whole box, the clear cells too. */
    view_point_draw_icon(canvas, &view_main_recess, &I_recess);
    view_ring_plate_draw(canvas, &view_main_up_plate, layout, flash, look);
    view_ring_plate_draw(canvas, &view_main_down_plate, layout, flash, look);
}

static void view_main_draw_side_actions(
    Canvas* canvas,
    const Layout* layout,
    const LayoutCell* flash,
    UnassignedLook look) {
    ViewPlate hold = view_plate_narrowed(&view_main_back.plate, view_main_back.hold_width);

    view_ring_plate_draw(canvas, &view_main_left_plate, layout, flash, look);
    view_ring_plate_draw(canvas, &view_main_right_plate, layout, flash, look);
    view_plate_draw_cleared_outline(canvas, &view_main_back.plate);
    view_plate_draw_fill(canvas, &hold);
    view_plate_draw_white_icon(canvas, &view_main_back.hold_mark, &I_back);
    view_plate_draw_white_str(canvas, &view_main_back.hold_text, "exit");
    view_point_draw_icon(canvas, &view_main_back.tap_mark, &I_options);
}

void view_main_draw(Canvas* canvas, const ViewState* state) {
    canvas_set_font(canvas, FontSecondary);

    if(state->sent != NULL) {
        ViewLabel sent = {.text = furi_string_alloc()};
        view_label_cut(canvas, &state->sent->label, view_main_sent.width, &sent);
        view_label_draw(canvas, view_main_sent.line.x, view_main_sent.line.y, &sent, ColorBlack);
        furi_string_free(sent.text);
    }

    if(state->legend) {
        view_main_draw_legend(canvas);
    } else {
        view_battery_draw(canvas, state->charge, state->charging);
    }

    UnassignedLook look = (UnassignedLook)state->options[OptionUnassigned];
    view_main_draw_ring(canvas, state->layout, state->flash, look);
    view_ok_button_draw(canvas, state->layout, state->flash, look);
    view_main_draw_side_actions(canvas, state->layout, state->flash, look);
}
