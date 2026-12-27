#include "view_voice.h"

#include <f0_claude_remote_icons.h>

#include "view_point.h"
#include "view_rectangle.h"
#include "view_screen.h"
#include "view_status_row.h"
#include "view_voice_button.h"

static const struct {
    ViewPoint microphone;
    ViewPoint title;
    int32_t hint_top;
    int32_t arrow_x;
} view_voice = {
    .microphone = {.x = 13, .y = 27},
    .title = {.x = 39, .y = 37},
    .hint_top = 41,
    .arrow_x = 73,
};

void view_voice_draw(Canvas* canvas, const Icon* mark, const char* name, Button button) {
    view_rectangle_draw_box(canvas, view_screen());
    canvas_set_color(canvas, ColorWhite);
    view_status_row_draw(canvas, mark, name);
    view_point_draw_icon(canvas, &view_voice.microphone, &I_microphone_large);
    canvas_set_font(canvas, FontPrimary);
    view_point_draw_str(canvas, &view_voice.title, "Listening");
    canvas_set_font(canvas, FontSecondary);

    const ViewVoiceButtonHint hint = {
        .ok_x = view_voice.title.x,
        .ok_text = "Release OK to stop",
        .x = view_voice.title.x,
        .before = "Release",
        .arrow_x = view_voice.arrow_x,
        .after = "to stop",
    };
    view_voice_button_draw_hint(canvas, view_voice.hint_top, &hint, button);

    canvas_set_color(canvas, ColorBlack);
}
