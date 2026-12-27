#include "view_no_link.h"

#include <f0_claude_remote_icons.h>

#include "view_line.h"
#include "view_plate.h"
#include "view_point.h"
#include "view_voice_button.h"

static const struct {
    ViewPoint message;
    int32_t hint_top;
    int32_t hint_x;
} view_no_link = {
    .message = {.x = 64, .y = 28},
    .hint_top = 34,
    .hint_x = 28,
};

static const struct {
    int32_t ok_hint_x;
    int32_t hint_x;
    int32_t arrow_x;
} view_no_link_voice_cut = {
    .ok_hint_x = 11,
    .hint_x = 13,
    .arrow_x = 107,
};

static const struct {
    ViewPlate plate;
    ViewPoint arrow;
    ViewPoint text;
    ViewPoint mark;
} view_no_link_switch = {
    .plate = {.x = 32, .y = 47, .width = 64},
    .arrow = {.x = 35, .y = 49},
    .text = {.x = 42, .y = 56},
    .mark = {.x = 86, .y = 48},
};

static const struct {
    ViewPlate plate;
    ViewPoint text;
} view_no_link_hold_legend = {
    .plate = {.x = 97, .y = 0, .width = 30},
    .text = {.x = 100, .y = 9},
};

static const char* const view_no_link_messages[LinkMAX] = {
    [LinkBluetooth] = "Reconnecting...",
    [LinkUsb] = "Connect the cable",
};

static void view_no_link_draw_message(Canvas* canvas, Link link) {
    canvas_set_font(canvas, FontPrimary);
    view_point_draw_str_centered(canvas, &view_no_link.message, view_no_link_messages[link]);
}

static void view_no_link_draw_switch_plate(Canvas* canvas, const Icon* switch_mark) {
    view_plate_draw_solid(canvas, &view_no_link_switch.plate);
    canvas_set_color(canvas, ColorWhite);
    view_point_draw_icon(canvas, &view_no_link_switch.arrow, &I_right);
    view_point_draw_str(canvas, &view_no_link_switch.text, "Switch to");
    view_point_draw_icon(canvas, &view_no_link_switch.mark, switch_mark);
    canvas_set_color(canvas, ColorBlack);
}

static void view_no_link_draw_hold_legend(Canvas* canvas) {
    view_plate_draw_solid(canvas, &view_no_link_hold_legend.plate);
    view_plate_draw_white_str(canvas, &view_no_link_hold_legend.text, "HOLD");
}

void view_no_link_draw(Canvas* canvas, Link link, const Icon* switch_mark) {
    view_no_link_draw_message(canvas, link);
    canvas_set_font(canvas, FontSecondary);
    view_line_draw_str(canvas, view_no_link.hint_x, view_no_link.hint_top, "Keys are not sent");
    view_no_link_draw_switch_plate(canvas, switch_mark);
    view_no_link_draw_hold_legend(canvas);
}

void view_no_link_draw_voice_cut(Canvas* canvas, Link link, Button button) {
    view_no_link_draw_message(canvas, link);
    canvas_set_font(canvas, FontSecondary);

    const ViewVoiceButtonHint hint = {
        .ok_x = view_no_link_voice_cut.ok_hint_x,
        .ok_text = "Voice stopped: release OK",
        .x = view_no_link_voice_cut.hint_x,
        .before = "Voice stopped: release",
        .arrow_x = view_no_link_voice_cut.arrow_x,
        .after = NULL,
    };
    view_voice_button_draw_hint(canvas, view_no_link.hint_top, &hint, button);
}
