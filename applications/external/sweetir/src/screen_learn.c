#include "screen_learn.h"
#include "ui_helpers.h"

static void draw_ir_waves_icon(Canvas* canvas, int32_t cx, int32_t cy) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, cx, cy + 6, 3);
    canvas_draw_circle(canvas, cx, cy + 6, 8);
    canvas_draw_circle(canvas, cx, cy + 6, 13);
    /* Mask lower half so only upward arcs remain */
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, cx - 15, cy + 7, 31, 15);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, cx, cy + 6, 3);
}

void screen_learn_draw(Canvas* canvas, const SweetIrState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 32, 13, AlignCenter, AlignBottom, "Learn");

    if(state->learn_button_name) {
        ui_draw_tiny_str_centered(canvas, 32, 24, state->learn_button_name);
    }

    draw_ir_waves_icon(canvas, 32, 54);

    canvas_set_color(canvas, ColorBlack);
    ui_draw_tiny_str_centered(canvas, 32, 82, "POINT REMOTE");
    ui_draw_tiny_str_centered(canvas, 32, 91, "PRESS BUTTON");

    ui_draw_return_icon(canvas, 12, 121);
    ui_draw_tiny_str_left(canvas, 19, 119, "TO CANCEL");
}
