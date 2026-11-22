#include <gui/canvas.h>
#include "app_clock.h"
#include "app_led.h"
#include "screens.h"
#include "screen_gameplay_render.h"

#define BOMB_HOLD_MS 1000

static bool ok_down;
static uint32_t ok_press_tick;
static bool quit_confirm;

static void flush_bomb_award(Game* g) {
    if (!g->bomb_earned_fx) return;

    g->bomb_earned_fx = false;
    app_led_bomb_earned();
}

void screen_gameplay_reset(void) {
    ok_down = false;
    ok_press_tick = 0;
    quit_confirm = false;
}

static void exit_gameplay(AppState* app) {
    game_quit(&app->game);

    app_set_screen(app, ScreenGameOver);
}

void screen_gameplay_start(AppState* app) {
    game_init(&app->game);
    app_set_screen(app, ScreenGameplay);
}

static void draw_quit_confirm(Canvas* c) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 24, 15, 80, 36);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str_aligned(c, 64, 22, AlignCenter, AlignCenter, "QUIT GAME?");
    canvas_draw_str_aligned(c, 64, 34, AlignCenter, AlignCenter, "BACK: RESUME");
    canvas_draw_str_aligned(c, 64, 44, AlignCenter, AlignCenter, "OK: QUIT");
}

void screen_gameplay_draw(Canvas* c, AppState* app, uint32_t now) {
    bool bomb_ready =
        ok_down && (now - ok_press_tick) >= app_clock_ms_to_ticks(BOMB_HOLD_MS);
    render_game(c, &app->game, now, bomb_ready);
    if (quit_confirm) draw_quit_confirm(c);
}

void screen_gameplay_input(AppState* app, const InputEvent* e, uint32_t now) {
    if (quit_confirm) {
        if (!is_press(e)) return;

        if (e->key == InputKeyBack) {
            quit_confirm = false;
        } else if (e->key == InputKeyOk) {
            exit_gameplay(app);
        }
        return;
    }

    if (e->key == InputKeyBack && is_press(e)) {
        quit_confirm = true;
        return;
    }

    Game* g = &app->game;

    if (e->key == InputKeyOk) {
        if (e->type == InputTypePress) {
            ok_down = true;
            ok_press_tick = now;
        } else if (e->type == InputTypeRelease && ok_down) {
            uint32_t held = now - ok_press_tick;
            ok_down = false;

            if (g->level_complete && g->player.alive) {
                game_next_level(g);
            } else if (
                held >= app_clock_ms_to_ticks(BOMB_HOLD_MS) && g->player.bombs > 0 &&
                g->player.alive) {
                game_bomb(g);
                app_led_bomb_used();
            } else {
                game_wait_turn(g);
            }

            flush_bomb_award(g);
            if (!g->player.alive) exit_gameplay(app);
        }
        return;
    }

    if (e->type != InputTypePress || !g->player.alive || g->level_complete) return;

    if (e->key == InputKeyUp) {
        game_player_move(g, DirUp);
    } else if (e->key == InputKeyRight) {
        game_player_move(g, DirRight);
    } else if (e->key == InputKeyDown) {
        game_player_move(g, DirDown);
    } else if (e->key == InputKeyLeft) {
        game_player_move(g, DirLeft);
    }

    flush_bomb_award(g);
    if (!g->player.alive) exit_gameplay(app);
}
