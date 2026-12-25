/* 
 * Copyright 2022 Eugene Kirzhanov
 * Use of this source code is governed by an MIT-style
 * license that can be found in the LICENSE file or at
 * https://opensource.org/licenses/MIT
 * 
 * Thanks to:
 *  - DroomOne: https://github.com/DroomOne/flipperzero-firmware
 *  - x27: https://github.com/x27/flipperzero-game15
 */

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <dolphin/dolphin.h>

#include <stddef.h>
#include <string.h>

#include "game_2048_draw.h"
#include "array_utils.h"

#define SAVING_DIRECTORY    EXT_PATH("apps_data/game_2048")
#define SAVING_FILENAME     SAVING_DIRECTORY "/game_2048.save"
#define SAVING_FILENAME_TMP SAVING_FILENAME ".tmp"

typedef struct {
    uint32_t points;
    bool is_table_updated;
} MoveResult;

static void input_callback(InputEvent* input_event, void* ctx) {
    furi_assert(ctx);
    // handle only press event, ignore repeat/release events
    if(input_event->type != InputTypePress) return;
    FuriMessageQueue* event_queue = ctx;
    furi_message_queue_put(event_queue, input_event, 0); // waiting here would block the GUI
}

static void draw_callback(Canvas* const canvas, void* ctx) {
    furi_assert(ctx);
    const GameState* game_state = ctx;
    furi_mutex_acquire(game_state->mutex, FuriWaitForever);
    game_2048_draw(canvas, game_state);
    furi_mutex_release(game_state->mutex);
}

void calculate_move_to_left(uint8_t arr[], MoveResult* const move_result) {
    uint8_t index = 0;
    uint8_t next_index;
    uint8_t offset;
    bool was_moved;
    while(index < CELLS_COUNT - 1) {
        // find offset from [index] to next non-empty value
        offset = 1;
        while(index + offset < CELLS_COUNT && arr[index + offset] == 0)
            offset++;

        // if all remaining values in this row are empty then go to next row
        if(index + offset >= CELLS_COUNT) break;

        // if current cell is empty then shift all cells [index+offset .. CELLS_COUNT-1] to [index]
        if(arr[index] == 0) {
            was_moved = shift_array_to_left(CELLS_COUNT, arr, index, offset);
            if(was_moved) move_result->is_table_updated = true;
        }

        next_index = index + 1;
        if(arr[next_index] == 0) {
            // find offset from [next_index] to next non-empty value
            offset = 1;
            while(next_index + offset < CELLS_COUNT && arr[next_index + offset] == 0)
                offset++;

            // if all remaining values in this row are empty then go to next row
            if(next_index + offset >= CELLS_COUNT) break;

            // if next cell is empty then shift cells [next_index+offset .. CELLS_COUNT-1] to [next_index]
            was_moved = shift_array_to_left(CELLS_COUNT, arr, next_index, offset);
            if(was_moved) move_result->is_table_updated = true;
        }

        if(arr[index] == arr[next_index] && arr[index] < CELL_VALUE_MAX) {
            arr[index]++;
            shift_array_to_left(CELLS_COUNT, arr, next_index, 1);

            move_result->is_table_updated = true;
            move_result->points += 2 << (arr[index] - 1);
        }

        index++;
    }
}

void move_left(uint8_t table[CELLS_COUNT][CELLS_COUNT], MoveResult* const move_result) {
    for(uint8_t row_index = 0; row_index < CELLS_COUNT; row_index++) {
        calculate_move_to_left(table[row_index], move_result);
    }
}

void move_right(uint8_t table[CELLS_COUNT][CELLS_COUNT], MoveResult* const move_result) {
    for(uint8_t row_index = 0; row_index < CELLS_COUNT; row_index++) {
        reverse_array(CELLS_COUNT, table[row_index]);
        calculate_move_to_left(table[row_index], move_result);
        reverse_array(CELLS_COUNT, table[row_index]);
    }
}

void move_up(uint8_t table[CELLS_COUNT][CELLS_COUNT], MoveResult* const move_result) {
    uint8_t column[CELLS_COUNT];
    for(uint8_t column_index = 0; column_index < CELLS_COUNT; column_index++) {
        get_column_from_array(CELLS_COUNT, CELLS_COUNT, table, column_index, column);
        calculate_move_to_left(column, move_result);
        set_column_to_array(CELLS_COUNT, CELLS_COUNT, table, column_index, column);
    }
}

void move_down(uint8_t table[CELLS_COUNT][CELLS_COUNT], MoveResult* const move_result) {
    uint8_t column[CELLS_COUNT];
    for(uint8_t column_index = 0; column_index < CELLS_COUNT; column_index++) {
        get_column_from_array(CELLS_COUNT, CELLS_COUNT, table, column_index, column);
        reverse_array(CELLS_COUNT, column);
        calculate_move_to_left(column, move_result);
        reverse_array(CELLS_COUNT, column);
        set_column_to_array(CELLS_COUNT, CELLS_COUNT, table, column_index, column);
    }
}

void add_new_digit(GameState* const game_state) {
    uint8_t empty_cell_indexes[CELLS_COUNT * CELLS_COUNT];
    uint8_t empty_cells_count = 0;
    for(uint8_t i = 0; i < CELLS_COUNT; i++) {
        for(uint8_t j = 0; j < CELLS_COUNT; j++) {
            if(game_state->table[i][j] == 0) {
                empty_cell_indexes[empty_cells_count++] = i * CELLS_COUNT + j;
            }
        }
    }
    if(empty_cells_count == 0) return;

    int random_empty_cell_index = empty_cell_indexes[random() % empty_cells_count];
    uint8_t row = random_empty_cell_index / CELLS_COUNT;
    uint8_t col = random_empty_cell_index % CELLS_COUNT;

    int random_value_percent = random() % 100;
    game_state->table[row][col] = random_value_percent < 90 ? 1 : 2; // 90% for 2, 10% for 4
}

void init_game(GameState* const game_state) {
    // The record is kept here, so that no way of ending a game loses it
    game_state->top_score = MAX(game_state->score, game_state->top_score);

    memset(game_state->table, 0, CELLS_COUNT * CELLS_COUNT * sizeof(uint8_t));
    add_new_digit(game_state);
    add_new_digit(game_state);

    game_state->score = 0;
    game_state->moves = 0;
    game_state->state = GameStateInProgress;
    game_state->selected_menu_item = 0;
}

// The save file is this struct, so this must never change
_Static_assert(sizeof(GameState) == 40, "save file");
_Static_assert(offsetof(GameState, table) == 5, "save file");
_Static_assert(offsetof(GameState, score) == 24, "save file");
_Static_assert(offsetof(GameState, moves) == 28, "save file");
_Static_assert(offsetof(GameState, top_score) == 36, "save file");

static bool load_game_file(Storage* storage, const char* path, GameState* game_state) {
    File* file = storage_file_alloc(storage);
    uint16_t bytes_readed = 0;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        bytes_readed = storage_file_read(file, game_state, sizeof(GameState));
    }
    storage_file_close(file);
    storage_file_free(file);

    if(bytes_readed != sizeof(GameState)) return false;
    bool is_empty = true;
    for(uint8_t i = 0; i < CELLS_COUNT; i++) {
        for(uint8_t j = 0; j < CELLS_COUNT; j++) {
            if(game_state->table[i][j] > CELL_VALUE_MAX) return false;
            if(game_state->table[i][j] != 0) is_empty = false;
        }
    }
    return !is_empty;
}

bool load_game(GameState* game_state) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    // The temporary file is the good one if the last save stopped while writing the main file
    bool loaded = load_game_file(storage, SAVING_FILENAME, game_state) ||
                  load_game_file(storage, SAVING_FILENAME_TMP, game_state) ||
                  load_game_file(storage, EXT_PATH("apps/Games/game_2048.save"), game_state);
    furi_record_close(RECORD_STORAGE);

    // A bad file may have been read
    if(!loaded) memset(game_state, 0, sizeof(GameState));
    game_state->state = GameStateInProgress;
    return loaded;
}

// Reads the file back: a write error can go unreported
static bool save_game_file(Storage* storage, const char* path, const GameState* game_state) {
    File* file = storage_file_alloc(storage);
    bool saved = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                 storage_file_write(file, game_state, sizeof(GameState)) == sizeof(GameState);
    saved = storage_file_close(file) && saved;
    storage_file_free(file);

    GameState check;
    return saved && load_game_file(storage, path, &check) &&
           memcmp(&check, game_state, sizeof(GameState)) == 0;
}

// One of the two files is good at any moment, so a failed save keeps the last good one.
// No storage_common_rename: it removes the old file before it copies the new one
bool save_game(const GameState* game_state) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SAVING_DIRECTORY);

    // After a failed save the temporary file can be the only good one, then it is left alone
    GameState check;
    const bool keep_tmp = !load_game_file(storage, SAVING_FILENAME, &check) &&
                          load_game_file(storage, SAVING_FILENAME_TMP, &check);
    const bool saved = (keep_tmp || save_game_file(storage, SAVING_FILENAME_TMP, game_state)) &&
                       save_game_file(storage, SAVING_FILENAME, game_state);
    if(saved) storage_common_remove(storage, SAVING_FILENAME_TMP);

    furi_record_close(RECORD_STORAGE);
    if(!saved) FURI_LOG_E("2048Game", "cannot save the game");
    return saved;
}

bool is_game_over(GameState* const game_state) {
    FURI_LOG_I("is_game_over", "====check====");

    // check if table contains at least one empty cell
    for(uint8_t i = 0; i < CELLS_COUNT; i++) {
        for(uint8_t j = 0; j < CELLS_COUNT; j++) {
            if(game_state->table[i][j] == 0) {
                FURI_LOG_I("is_game_over", "has empty cells");
                return false;
            }
        }
    }
    FURI_LOG_I("is_game_over", "no empty cells");

    uint8_t tmp_table[CELLS_COUNT][CELLS_COUNT];
    MoveResult tmp_move_result = {0};

    // check if we can move to any direction
    memcpy(tmp_table, game_state->table, CELLS_COUNT * CELLS_COUNT * sizeof(uint8_t));
    move_left(tmp_table, &tmp_move_result);
    if(tmp_move_result.is_table_updated) return false;
    FURI_LOG_I("is_game_over", "can't move left");

    memcpy(tmp_table, game_state->table, CELLS_COUNT * CELLS_COUNT * sizeof(uint8_t));
    move_right(tmp_table, &tmp_move_result);
    if(tmp_move_result.is_table_updated) return false;
    FURI_LOG_I("is_game_over", "can't move right");

    memcpy(tmp_table, game_state->table, CELLS_COUNT * CELLS_COUNT * sizeof(uint8_t));
    move_up(tmp_table, &tmp_move_result);
    if(tmp_move_result.is_table_updated) return false;
    FURI_LOG_I("is_game_over", "can't move up");

    memcpy(tmp_table, game_state->table, CELLS_COUNT * CELLS_COUNT * sizeof(uint8_t));
    move_down(tmp_table, &tmp_move_result);
    if(tmp_move_result.is_table_updated) return false;
    FURI_LOG_I("is_game_over", "can't move down");

    return true;
}

static void move_menu_selection(GameState* game_state, InputKey key, int8_t count) {
    int8_t selected = game_state->selected_menu_item;
    if(key == InputKeyUp) selected = selected > 0 ? selected - 1 : count - 1;
    if(key == InputKeyDown) selected = selected < count - 1 ? selected + 1 : 0;
    game_state->selected_menu_item = selected;
}

int32_t game_2048_app() {
    GameState* game_state = malloc(sizeof(GameState));
    if(!load_game(game_state)) {
        init_game(game_state);
    }

    MoveResult* move_result = malloc(sizeof(MoveResult));

    game_state->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!game_state->mutex) {
        FURI_LOG_E("2048Game", "cannot create mutex\r\n");
        free(game_state);
        return 255;
    }

    InputEvent input;
    FuriMessageQueue* event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, game_state);
    view_port_input_callback_set(view_port, input_callback, event_queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    // Call dolphin deed on game start
    dolphin_deed(DolphinDeedPluginGameStart);

    bool is_finished = false;
    while(!is_finished) {
        bool should_save = false;
        bool should_exit = false;
        FuriStatus event_status = furi_message_queue_get(event_queue, &input, FuriWaitForever);
        if(event_status == FuriStatusOk) {
            furi_mutex_acquire(game_state->mutex, FuriWaitForever);

            switch(game_state->state) {
            case GameStateMenu:
                move_menu_selection(game_state, input.key, MENU_ITEMS_COUNT);
                if(input.key == InputKeyBack) {
                    game_state->state = GameStateInProgress;
                } else if(input.key == InputKeyOk) {
                    if(game_state->selected_menu_item == MenuItemResume) {
                        game_state->state = GameStateInProgress;
                    } else if(game_state->selected_menu_item == MenuItemSaveAndExit) {
                        should_exit = true;
                    } else if(game_state->moves > 0) {
                        game_state->state = GameStateNewGame;
                    } else {
                        init_game(game_state);
                    }
                }
                break;
            case GameStateNewGame:
                if(input.key == InputKeyRight) {
                    init_game(game_state);
                    should_save = true;
                } else if(input.key == InputKeyLeft || input.key == InputKeyBack) {
                    game_state->state = GameStateMenu;
                }
                break;
            case GameStateInProgress:
                move_result->is_table_updated = false;
                move_result->points = 0;

                switch(input.key) {
                case InputKeyLeft:
                    move_left(game_state->table, move_result);
                    break;
                case InputKeyRight:
                    move_right(game_state->table, move_result);
                    break;
                case InputKeyUp:
                    move_up(game_state->table, move_result);
                    break;
                case InputKeyDown:
                    move_down(game_state->table, move_result);
                    break;
                case InputKeyOk:
                    game_state->state = GameStateMenu;
                    game_state->selected_menu_item = 0;
                    break;
                case InputKeyBack:
                    should_exit = true;
                    break;
                case InputKeyMAX:
                    break;
                }
                game_state->score += move_result->points;

                if(move_result->is_table_updated) {
                    game_state->moves++;
                    add_new_digit(game_state);
                }

                if(is_game_over(game_state)) {
                    game_state->state = GameStateGameOver;
                    game_state->selected_menu_item = 0;
                }

                break;
            case GameStateGameOver:
                move_menu_selection(game_state, input.key, GAME_OVER_ITEMS_COUNT);
                if(input.key == InputKeyOk || input.key == InputKeyBack) {
                    should_exit = input.key == InputKeyBack ||
                                  game_state->selected_menu_item == GameOverItemExit;
                    should_save = true;
                    init_game(game_state);
                }
                break;
            case GameStateSaveFailed:
                if(input.key == InputKeyRight) {
                    is_finished = true;
                } else if(input.key == InputKeyLeft || input.key == InputKeyBack) {
                    game_state->state = GameStateInProgress;
                }
                break;
            }

            furi_mutex_release(game_state->mutex);

            // Not under the mutex: the card can be slow, and the GUI waits for the mutex
            if(should_save || should_exit) {
                const bool saved = save_game(game_state);
                is_finished = should_exit && saved;
                if(should_exit && !saved) {
                    furi_mutex_acquire(game_state->mutex, FuriWaitForever);
                    game_state->state = GameStateSaveFailed;
                    furi_mutex_release(game_state->mutex);
                    // Keys pressed during the save are not answers to this question
                    furi_message_queue_reset(event_queue);
                }
            }
            view_port_update(view_port);
        }
    }

    gui_remove_view_port(gui, view_port);
    furi_record_close(RECORD_GUI);

    view_port_free(view_port);

    furi_message_queue_free(event_queue);

    furi_mutex_free(game_state->mutex);

    free(game_state);
    free(move_result);

    return 0;
}
