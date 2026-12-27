#include "screen_about.h"
#include "ui_helpers.h"

#ifndef FAP_VERSION
#define FAP_VERSION "0.9"
#endif

void screen_about_draw(Canvas* canvas, const SweetIrState* state) {
    UNUSED(state);

    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 2, 11, AlignLeft, AlignBottom, "SweetIR");

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 2, 20, AlignLeft, AlignBottom, "Version " FAP_VERSION);

    ui_draw_tiny_str_left(canvas, 2, 32, "A CUTE REMOTE");
    ui_draw_tiny_str_left(canvas, 2, 39, "FOR YOUR");
    ui_draw_tiny_str_left(canvas, 2, 46, "TELEVISIONS.");
    ui_draw_tiny_str_left(canvas, 2, 53, "MADE BY");
    ui_draw_tiny_str_left(canvas, 2, 60, "SWEETPALMA");
    ui_draw_tiny_str_left(canvas, 2, 67, "WITH LOVE.");

    ui_draw_tiny_str_left(canvas, 2, 83, "D-PAD");
    ui_draw_tiny_str_left(canvas, 39, 83, "MOVE");

    ui_draw_tiny_str_left(canvas, 2, 91, "OK");
    ui_draw_tiny_str_left(canvas, 39, 91, "PRESS");

    ui_draw_tiny_str_left(canvas, 2, 99, "OK (HOLD)");
    ui_draw_tiny_str_left(canvas, 39, 99, "EDIT");

    ui_draw_return_icon(canvas, 15, 121);
    ui_draw_tiny_str_left(canvas, 22, 119, "TO MENU");
}

void screen_about_input(SweetIrState* state, InputKey key, InputType type) {
    if(type != InputTypeShort) return;
    if(key == InputKeyBack || key == InputKeyOk) {
        state->screen = ScreenMenu;
        state->ok_pressed = false;
    }
}
