#include "view_battery.h"

#include <f0_claude_remote_icons.h>

#include "../core/charge.h"
#include "view_point.h"
#include "view_rectangle.h"

static const struct {
    ViewRectangle bar;
    ViewPoint icon;
    ViewPoint lightning;
} view_battery = {
    .bar = {.x = 101, .y = 4, .width = 20, .height = 4},
    .icon = {.x = 99, .y = 2},
    .lightning = {.x = 107, .y = 1},
};

/* As the firmware's status bar draws it (power.c:17-48); u8g2 draws no box of zero width
 * (u8g2_box.c:40). */
void view_battery_draw(Canvas* canvas, uint8_t charge, bool charging) {
    view_point_draw_icon(canvas, &view_battery.icon, &I_battery);

    ViewRectangle bar = view_battery.bar;
    bar.width = charge_cells(charge, view_battery.bar.width);

    if(bar.width > 0) {
        view_rectangle_draw_box(canvas, &bar);
    }

    if(charging) {
        canvas_set_bitmap_mode(canvas, true);
        canvas_set_color(canvas, ColorWhite);
        view_point_draw_icon(canvas, &view_battery.lightning, &I_charging_lightning_mask);
        canvas_set_color(canvas, ColorBlack);
        view_point_draw_icon(canvas, &view_battery.lightning, &I_charging_lightning);
        canvas_set_bitmap_mode(canvas, false);
    }
}
