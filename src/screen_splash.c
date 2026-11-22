#include <gui/canvas.h>
#include <stdio.h>
#include "app_clock.h"
#include "screen_splash.h"
#include "screens.h"

#define SPLASH_MS 2000

static uint32_t splash_start;

void screen_splash_draw_bitmap(Canvas* c) {
    canvas_draw_xbm(c, 0, 0, SPLASH_BITMAP_WIDTH, SPLASH_BITMAP_HEIGHT, splash_bitmap);
}

void screen_splash_reset(void) {
    splash_start = app_clock_now();
}

void screen_splash_draw(Canvas* c, AppState* app, uint32_t now) {
    UNUSED(app);
    UNUSED(now);
    canvas_set_color(c, ColorBlack);
    screen_splash_draw_bitmap(c);

    char version[16];
    snprintf(version, sizeof(version), "v%s", FAP_VERSION);
    canvas_set_font(c, FontSecondary);

    int text_w = (int)canvas_string_width(c, version);
    int box_w = text_w + 4;
    int box_h = (int)canvas_current_font_height(c) - 2;
    int box_x = (int)canvas_width(c) - box_w;

    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, box_x, 0, box_w, box_h);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str_aligned(c, (int)canvas_width(c) - 2, 1, AlignRight, AlignTop, version);
}

void screen_splash_input(AppState* app, const InputEvent* e, uint32_t now) {
    UNUSED(now);
    if (is_press(e)) app_set_screen(app, ScreenMenu);
}

void screen_splash_tick(AppState* app, uint32_t now) {
    if ((now - splash_start) >= app_clock_ms_to_ticks(SPLASH_MS)) {
        app_set_screen(app, ScreenMenu);
    }
}
