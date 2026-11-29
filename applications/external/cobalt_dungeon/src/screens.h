#pragma once

#include <furi.h>
#include <gui/canvas.h>
#include <input/input.h>
#include <storage/storage.h>
#include <stdbool.h>
#include <stdint.h>
#include "high_scores.h"
#include "screen_gameplay_game.h"

// Shared vertical position for screen titles.
#define SCREEN_TITLE_Y 9

typedef enum {
    ScreenSplash,
    ScreenMenu,
    ScreenHighScores,
    ScreenHelp,
    ScreenGameplay,
    ScreenGameOver,
    ScreenCount,
} Screen;

typedef struct {
    Game game;
    FuriMessageQueue* input_queue;
    volatile bool exit_requested;
    Screen screen;
    Storage* storage;
    HighScoreTable scores;
} AppState;

void app_set_screen(AppState* app, Screen screen);

// Screen-local state reset hooks, called by app_set_screen() on entry.
void screen_splash_reset(void);
void screen_high_scores_reset(void);
void screen_help_reset(void);
void screen_gameplay_reset(void);
void screen_game_over_reset(void);

static inline bool is_press(const InputEvent* e) {
    return e->type == InputTypePress;
}

static inline bool is_press_or_repeat(const InputEvent* e) {
    return e->type == InputTypePress || e->type == InputTypeRepeat;
}

// Splash screen
void screen_splash_draw_bitmap(Canvas* c);
void screen_splash_draw(Canvas* c, AppState* app, uint32_t now);
void screen_splash_input(AppState* app, const InputEvent* e, uint32_t now);
void screen_splash_tick(AppState* app, uint32_t now);

// Main menu
void screen_main_menu_draw(Canvas* c, AppState* app, uint32_t now);
void screen_main_menu_input(AppState* app, const InputEvent* e, uint32_t now);

// High scores
void screen_high_scores_draw(Canvas* c, AppState* app, uint32_t now);
void screen_high_scores_input(AppState* app, const InputEvent* e, uint32_t now);
void screen_high_scores_load(AppState* app);
void screen_high_scores_add(
    AppState* app,
    const char* initials,
    uint32_t score,
    uint16_t level,
    uint8_t cause);

// Help
void screen_help_draw(Canvas* c, AppState* app, uint32_t now);
void screen_help_input(AppState* app, const InputEvent* e, uint32_t now);

// Gameplay (including its quit-confirmation modal)
void screen_gameplay_start(AppState* app);
void screen_gameplay_draw(Canvas* c, AppState* app, uint32_t now);
void screen_gameplay_input(AppState* app, const InputEvent* e, uint32_t now);

// Game over screen (including optional initials entry)
void screen_game_over_draw(Canvas* c, AppState* app, uint32_t now);
void screen_game_over_input(AppState* app, const InputEvent* e, uint32_t now);
