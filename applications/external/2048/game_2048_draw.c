/* 
 * Copyright 2022 Eugene Kirzhanov
 * Use of this source code is governed by an MIT-style
 * license that can be found in the LICENSE file or at
 * https://opensource.org/licenses/MIT
 *
 */

#include "game_2048_draw.h"
#include "digits.h"
#include "ink/ink.h"

#include <stdio.h>
#include <string.h>

_Static_assert(COUNT_OF(digits) == CELL_VALUE_MAX, "one picture per value");

#define CELL_INNER_SIZE 14
#define FRAME_LEFT      10
#define FRAME_TOP       1
#define FRAME_SIZE      61

static const char* const menu_items[MENU_ITEMS_COUNT] = {
    [MenuItemResume] = "Resume",
    [MenuItemNewGame] = "New game",
    [MenuItemSaveAndExit] = "Save and exit",
};
static const char* const game_over_items[GAME_OVER_ITEMS_COUNT] = {
    [GameOverItemNewGame] = "New game",
    [GameOverItemExit] = "Exit",
};

static void draw_frame(Canvas* canvas) {
    canvas_draw_frame(canvas, FRAME_LEFT, FRAME_TOP, FRAME_SIZE, FRAME_SIZE);

    uint8_t offs = FRAME_LEFT + CELL_INNER_SIZE + 1;
    for(uint8_t i = 0; i < CELLS_COUNT - 1; i++) {
        canvas_draw_line(canvas, offs, FRAME_TOP + 1, offs, FRAME_TOP + FRAME_SIZE - 2);
        offs += CELL_INNER_SIZE + 1;
    }
    offs = FRAME_TOP + CELL_INNER_SIZE + 1;
    for(uint8_t i = 0; i < CELLS_COUNT - 1; i++) {
        canvas_draw_line(canvas, FRAME_LEFT + 1, offs, FRAME_LEFT + FRAME_SIZE - 2, offs);
        offs += CELL_INNER_SIZE + 1;
    }
}

static void draw_digit(Canvas* canvas, uint8_t row, uint8_t column, uint8_t value) {
    if(value == 0) return;

    uint8_t left = FRAME_LEFT + 1 + (column * (CELL_INNER_SIZE + 1));
    uint8_t top = FRAME_TOP + 1 + (row * (CELL_INNER_SIZE + 1));

    for(uint8_t r = 0; r < CELL_INNER_SIZE; r++) {
        for(uint8_t c = 0; c < CELL_INNER_SIZE; c++) {
            if(digits[value - 1][r][c] == 1) {
                canvas_draw_dot(canvas, left + c, top + r);
            }
        }
    }
}

static void draw_table(Canvas* canvas, const uint8_t table[CELLS_COUNT][CELLS_COUNT]) {
    for(uint8_t row = 0; row < CELLS_COUNT; row++) {
        for(uint8_t column = 0; column < CELLS_COUNT; column++) {
            draw_digit(canvas, row, column, table[row][column]);
        }
    }
}

static void draw_items(
    Canvas* canvas,
    int32_t top,
    const char* const items[],
    int32_t count,
    int32_t selected) {
    canvas_set_font(canvas, FontSecondary);
    for(int32_t i = 0; i < count; i++) {
        const int32_t y = top + i * INK_ROW_H;
        canvas_draw_str(canvas, 29, y + 9, items[i]);
        if(i == selected) ink_focus(canvas, 25, y, 78, INK_ROW_H);
    }
}

// A question with something to lose: Left goes back, Right agrees
static void draw_question(
    Canvas* canvas,
    const char* title,
    const char* text,
    const char* left,
    const char* right) {
    const int32_t top = ink_sheet(canvas, 108, 34);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, top + 14, AlignCenter, AlignBottom, title);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, top + 27, AlignCenter, AlignBottom, text);
    ink_keys(canvas, left, NULL, right);
}

static void draw_game_over(Canvas* canvas, const GameState* game_state) {
    char text[32];
    const bool record_broken = game_state->score > game_state->top_score;
    snprintf(
        text, sizeof(text), record_broken ? "New top score: %lu" : "Score: %lu", game_state->score);

    const int32_t top = ink_sheet(canvas, 112, 54);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, top + 13, AlignCenter, AlignBottom, "Game over");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, top + 24, AlignCenter, AlignBottom, text);
    draw_items(
        canvas, top + 27, game_over_items, GAME_OVER_ITEMS_COUNT, game_state->selected_menu_item);
}

void game_2048_draw(Canvas* canvas, const GameState* game_state) {
    canvas_clear(canvas);

    draw_frame(canvas);
    draw_table(canvas, game_state->table);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 128, FRAME_TOP, AlignRight, AlignTop, "Score");
    canvas_draw_str_aligned(canvas, 128, FRAME_TOP + 20, AlignRight, AlignTop, "Moves");
    canvas_draw_str_aligned(canvas, 128, FRAME_TOP + 40, AlignRight, AlignTop, "Top Score");

    int bufSize = 12;
    char buf[bufSize];
    snprintf(buf, sizeof(buf), "%lu", game_state->score);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 128, FRAME_TOP + 10, AlignRight, AlignTop, buf);

    memset(buf, 0, bufSize);
    snprintf(buf, sizeof(buf), "%lu", game_state->moves);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 128, FRAME_TOP + 30, AlignRight, AlignTop, buf);

    memset(buf, 0, bufSize);
    snprintf(buf, sizeof(buf), "%lu", MAX(game_state->score, game_state->top_score));
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 128, FRAME_TOP + 50, AlignRight, AlignTop, buf);

    switch(game_state->state) {
    case GameStateMenu:
        draw_items(
            canvas,
            ink_sheet(canvas, 84, 42) + 3,
            menu_items,
            MENU_ITEMS_COUNT,
            game_state->selected_menu_item);
        break;
    case GameStateNewGame:
        draw_question(canvas, "New game?", "This game will be lost", "Cancel", "New game");
        break;
    case GameStateSaveFailed:
        draw_question(canvas, "Not saved", "Check the SD card", "Back", "Exit anyway");
        break;
    case GameStateGameOver:
        draw_game_over(canvas, game_state);
        break;
    case GameStateInProgress:
        break;
    }
}
