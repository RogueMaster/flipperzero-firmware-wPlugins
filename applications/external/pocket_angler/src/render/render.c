// Pocket Angler - rendering entry point: clears the canvas and dispatches to
// the screen drawers.
//
// Pure drawing code: reads GameState and public game accessors, never
// mutates state and never touches furi/storage.
//   render_scene.c  shared primitives (play top bar, sky, water, seabed, boat/rod,
//                   lure, ripple, badge, fish sprites + population, line, gauge)
//   render_play.c   cast, wait, retrieve, fight screens
//   render_menus.c  title, mode select, dock (cast/shop/log), result, summary,
//                   pause overlay

#include "../game/game.h"
#include "render.h"

void game_draw(Canvas* canvas, const GameState* state) {
    // The GUI resets the canvas before the draw callback, but clearing here
    // keeps the emulator's render path identical to the device.
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_clear(canvas);

    switch(state->screen) {
    case ScreenTitle:
        draw_title(canvas, state);
        break;
    case ScreenModeSelect:
        draw_mode_select(canvas, state);
        break;
    case ScreenDock:
        draw_dock(canvas, state);
        break;
    case ScreenLog:
        draw_log(canvas, state);
        break;
    case ScreenShop:
        draw_shop(canvas, state);
        break;
    case ScreenLogDetail:
        draw_log_detail(canvas, state);
        break;
    case ScreenGear:
        draw_gear(canvas, state);
        break;
    case ScreenCast:
        draw_cast(canvas, state);
        break;
    case ScreenWait:
        draw_wait(canvas, state);
        break;
    case ScreenFight:
        draw_fight(canvas, state);
        break;
    case ScreenRetrieve:
        draw_retrieve(canvas, state);
        break;
    case ScreenResult:
        draw_result(canvas, state);
        break;
    case ScreenSummary:
        draw_summary(canvas, state);
        break;
    }

    if(state->paused) {
        draw_pause(canvas, state);
    }
}
