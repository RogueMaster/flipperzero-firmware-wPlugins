#include "view_stopped.h"

#include <f0_claude_remote_icons.h>

#include "view_plate.h"
#include "view_point.h"

static const struct {
    ViewPlate plate;
    ViewPoint title;
    ViewPoint hint;
    ViewPoint mark;
    ViewPoint text;
} view_stopped = {
    .plate = {.x = 48, .y = 47, .width = 33},
    .title = {.x = 17, .y = 28},
    .hint = {.x = 28, .y = 41},
    .mark = {.x = 51, .y = 49},
    .text = {.x = 62, .y = 56},
};

void view_stopped_draw(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    view_point_draw_str(canvas, &view_stopped.title, "Reconnect stopped");
    canvas_set_font(canvas, FontSecondary);
    view_point_draw_str(canvas, &view_stopped.hint, "Any button: retry");
    view_plate_draw_outline(canvas, &view_stopped.plate);
    view_point_draw_icon(canvas, &view_stopped.mark, &I_back);
    view_point_draw_str(canvas, &view_stopped.text, "exit");
}
