// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the RAM version's own screens, a part of the setup plugin
// (setup_plugin.c): Bluetooth, the controls, the end of the level.
#include <bt/bt_service/bt.h>
#include <gui/elements.h>

// Bluetooth: a phone app's session takes ~8 KB of the heap, and more as the
// phone asks for things, which runs the firmware out of memory in play. On, it
// is turned off for the game when the player says OK (the phone is let go, no
// advertising), and the app turns it back on at the end; false: the player
// would rather leave.
static bool bluetooth_off(Setup* s) {
    if(!furi_hal_bt_is_active()) return true; // off in the settings
    show_text("Bluetooth is on", "Doom needs its memory", "OK: off until you quit", "Back: exit");
    if(wait_press(1 << InputKeyOk | 1 << InputKeyBack) != InputKeyOk) return false;
    Bt* bt = furi_record_open(RECORD_BT);
    bt_disconnect(bt); // the phone's session closed, no advertising
    furi_record_close(RECORD_BT);
    s->bt_was_on = true;
    return true;
}

// The start screen (DOOM RAM): what each button does, drawn over a blank frame.

// an arrow 7 wide, 4 deep, its tip at (x, y): dir 0 up, 1 down, 2 left, 3 right
static void arrow(Canvas* canvas, int x, int y, int dir) {
    for(int i = 0; i < 4; i++) {
        if(dir == 0) canvas_draw_line(canvas, x - i, y + i, x + i, y + i);
        if(dir == 1) canvas_draw_line(canvas, x - i, y - i, x + i, y - i);
        if(dir == 2) canvas_draw_line(canvas, x + i, y - i, x + i, y + i);
        if(dir == 3) canvas_draw_line(canvas, x - i, y - i, x - i, y + i);
    }
}

// a label at the right, a line to it from (x, y) on the pad
#define LABEL_X 54
static void label(Canvas* canvas, int x, int y, int row_y, const char* text) {
    canvas_draw_line(canvas, x, y, LABEL_X - 3, row_y);
    canvas_draw_dot(canvas, x, y);
    canvas_draw_str(canvas, LABEL_X, row_y + 3, text);
}

// The Flipper's buttons as they are: the pad with OK in the middle, Back
// below at its right; a line from each to what it does in the game.
static void start_overlay(Canvas* canvas, void* context) {
    UNUSED(context);
    enum {
        CX = 18,
        CY = 24,
        R = 17,
        BX = 41,
        BY = 45
    };
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    canvas_draw_circle(canvas, CX, CY, R); // the pad
    canvas_draw_circle(canvas, CX, CY, 7); // OK
    canvas_draw_str_aligned(canvas, CX + 1, CY, AlignCenter, AlignCenter, "OK");
    arrow(canvas, CX, CY - R + 3, 0);
    arrow(canvas, CX, CY + R - 3, 1);
    arrow(canvas, CX - R + 3, CY, 2);
    arrow(canvas, CX + R - 3, CY, 3);

    canvas_draw_circle(canvas, BX, BY, 6); // Back: a return arrow
    canvas_draw_line(canvas, BX - 2, BY, BX - 2, BY + 2);
    canvas_draw_dot(canvas, BX - 3, BY + 1);
    canvas_draw_line(canvas, BX - 2, BY + 1, BX + 2, BY + 1);
    canvas_draw_line(canvas, BX + 2, BY + 1, BX + 2, BY - 2);
    canvas_draw_line(canvas, BX + 2, BY - 2, BX - 1, BY - 2);

    label(canvas, CX + 4, CY - R + 4, 6, "forward");
    label(canvas, CX + 5, CY - 6, 14, "fire");
    label(canvas, CX + R - 2, CY, 22, "turn");
    label(canvas, CX + 4, CY + R - 4, 30, "backward");
    label(canvas, BX + 6, BY - 3, 38, "use, hold: quit");
    label(canvas, BX + 6, BY + 1, 46, "x2: screenshot");

    elements_button_left(canvas, "Screen");
    elements_button_center(canvas, "Play");
}

static bool start_screen(Setup* s, bool calibrated) {
    if(!calibrated) calibration_run(s->display, s->frame, &s->gray, s->input, s->storage);
    while(true) {
        memset(s->frame, 0, FZ_GRAY_BYTES);
        gray_display_set_overlay(s->display, start_overlay, NULL);
        const InputKey key = wait_press(1 << InputKeyOk | 1 << InputKeyLeft | 1 << InputKeyBack);
        gray_display_set_overlay(s->display, NULL, NULL);
        if(key != InputKeyLeft) return key == InputKeyOk;
        calibration_run(s->display, s->frame, &s->gray, s->input, s->storage);
    }
}

// The end of the level (FZ_EXIT_LEVEL_DONE): where the whole game is.
static void level_done_overlay(Canvas* canvas, void* context) {
    UNUSED(context);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, "Level complete!");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 14, AlignCenter, AlignTop, "The whole episode, music");
    canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignTop, "and saves: Real DOOM (full)");
    canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignTop, "github.com/HedgDifuse/");
    canvas_draw_str_aligned(canvas, 64, 41, AlignCenter, AlignTop, "flipper-doom");
    elements_button_center(canvas, "OK");
}

static void level_done(Setup* s) {
    memset(s->frame, 0, GRAY_FRAME_SIZE);
    gray_display_set_overlay(s->display, level_done_overlay, NULL);
    wait_press(1 << InputKeyOk | 1 << InputKeyBack);
    gray_display_set_overlay(s->display, NULL, NULL);
}
