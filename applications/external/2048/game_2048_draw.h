#pragma once

#include <furi.h>
#include <gui/canvas.h>

#define CELLS_COUNT    4
#define CELL_VALUE_MAX 16 // 2 to the power of 16, the last one with a picture

typedef enum {
    MenuItemResume,
    MenuItemNewGame,
    MenuItemSaveAndExit,
    MENU_ITEMS_COUNT,
} MenuItem;

typedef enum {
    GameOverItemNewGame,
    GameOverItemExit,
    GAME_OVER_ITEMS_COUNT,
} GameOverItem;

typedef enum {
    GameStateMenu,
    GameStateInProgress,
    GameStateGameOver,
    GameStateNewGame, // asks before the current game is lost
    GameStateSaveFailed, // asks before leaving without a save
} State;

// Saved to the SD card as it is: another order or size of the fields breaks the saved games
typedef struct {
    FuriMutex* mutex;
    State state;
    uint8_t table[CELLS_COUNT][CELLS_COUNT];
    uint32_t score;
    uint32_t moves;
    int8_t selected_menu_item;
    uint32_t top_score;
} GameState;

void game_2048_draw(Canvas* canvas, const GameState* game_state);
