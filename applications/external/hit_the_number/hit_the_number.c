// HIT THE NUMBER is a simple logic/guessing game. It is best played with 2 people using a pen and paper,
// taking turns guessing the other person's 4 digits number in 10 tries. Due to the limited room on the
// Flipper Zero, I adapted it to 9 tries to guess which make it slightly more difficult.
// My mom taught me this game when I was a little boy and I programmed it countless times in
// many devices over the years.

// RULES:

/*

        "HIT THE NUMBER!\n\n"
        "Guess Flipper's 4-digit\n"
        "number in 9 tries.\n\n"
        "No digit repeats. Zero is\n"
        "allowed, even first.\n\n"
        "Use the D-pad to highlight\n"
        "a digit and press OK to use.\n"
        "Selected digits cannot be\n"
        "used twice in one guess.\n\n"
        "Use < to erase a digit.\n"
        "Submit becomes available\n"
        "after entering 4 digits.\n\n"
        "Example secret: 0597\n\n"
        "Guess: 5291-11\n\n"
        "The first 1 after the - is\n"
        "Bullseyes: right digit in\n"
        "the right position (9).\n\n"
        "The second 1 is Hits: right\n"
        "digit but wrong position (5).\n\n"
        "So guess 5291 gives 1 bullseye"
        "and 1 hit.\n\n"
        "A guess of 1482-00 means\n"
        "none of those four digits\n"
        "are in the secret.\n\n"
        "Get 4 Bullseyes to win!\n\n"
        "Hit Back to return\n"
        "to the game menu."

*/

// Scene manager, dispatcher and view setup adapted from Derek Jamison's Basic Scenes tutorial
// Adapted UI setup: MIT License, Copyright (c) 2023 Derek Jamison.
// Full notice: https://github.com/jamisonderek/flipper-zero-tutorials/blob/main/LICENSE

#include <furi.h>
#include <furi_hal_random.h>

#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/widget.h>
#include <gui/modules/submenu.h>

#include "hit_the_number_icons.h"

bool TEST_MODE = false; // when true, shows the secret during play for testing.

#define SECRET_LENGTH 4
#define MAX_GUESSES 9

typedef enum {
    SceneMainMenu,
    SceneGame,
    SceneRules,
    ScenesCount,
} Scene;

typedef enum {
    SceneSubmenuView,
    SceneWidgetView,
    SceneGameView,
} SceneView;

typedef enum {
    SceneMainMenuGame,
    SceneMainMenuRules,
} MainMenuSceneIndex;

typedef enum {
    GameEvent,
    RulesEvent,
} MainMenuEvent;

typedef enum {
    KeyDigit0 = 0,
    KeyDigit1,
    KeyDigit2,
    KeyDigit3,
    KeyDigit4,
    KeyDigit5,
    KeyDigit6,
    KeyDigit7,
    KeyDigit8,
    KeyDigit9,
    KeyBackspace,
    KeySubmit,
    KeyGiveUp,
} GameKey;

typedef struct {
    uint8_t digits[SECRET_LENGTH];
    uint8_t bullseyes;
    uint8_t hits;
} GuessResult;

typedef struct {
    uint8_t secret[SECRET_LENGTH];

    uint8_t current_guess[SECRET_LENGTH];
    uint8_t current_length;
    bool digit_used[10];

    GuessResult guesses[MAX_GUESSES];
    uint8_t guess_count;

    GameKey selected_key;

    bool secret_revealed;
    bool game_over;
    bool game_won;

    enum {
        GamePromptNone,
        GamePromptQuit,
        GamePromptGiveUp,
    } prompt;
    bool prompt_yes_selected;
} GameModel;

typedef struct App {
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Widget* widget;
    View* game_view;
} App;


static void game_reset(App* app);
static void game_draw_callback(Canvas* canvas, void* model);
static bool game_input_callback(InputEvent* event, void* context);

/* main menu selection */
static void menu_callback(void* context, uint32_t index) {
    App* app = context;

    switch(index) {
    case SceneMainMenuGame:
        scene_manager_handle_custom_event(app->scene_manager, GameEvent);
        break;

    case SceneMainMenuRules:
        scene_manager_handle_custom_event(app->scene_manager, RulesEvent);
        break;

    default:
        break;
    }
}

/* main menu display */
static void main_menu_scene_on_enter(void* context) {
    App* app = context;

    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Hit The Number!");
    submenu_add_item(
        app->submenu, "Play The Game", SceneMainMenuGame, menu_callback, app);
    submenu_add_item(app->submenu, "Rules", SceneMainMenuRules, menu_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, SceneSubmenuView);
}

/* main menu events */
static bool main_menu_scene_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case GameEvent:
            scene_manager_next_scene(app->scene_manager, SceneGame);
            consumed = true;
            break;

        case RulesEvent:
            scene_manager_next_scene(app->scene_manager, SceneRules);
            consumed = true;
            break;

        default:
            break;
        }
    }

    return consumed;
}

static void main_menu_scene_on_exit(void* context) {
    App* app = context;
    submenu_reset(app->submenu);
}

/* ---------- Game logic ---------- */

static bool game_key_is_enabled(const GameModel* model, GameKey key) {
    /*
     * At game end, the only active control becomes NEw GAME (was GIVE UP during play)
     */
    if(model->game_over) {
        return key == KeyGiveUp;
    }

    if(key <= KeyDigit9) {
        return !model->digit_used[key] && model->current_length < SECRET_LENGTH;
    }

    if(key == KeyBackspace) {
        return model->current_length > 0;
    }

    if(key == KeySubmit) {
        return model->current_length == SECRET_LENGTH;
    }

    return true;
}

// generate 4 digit "random" number with no digit repeaqts. 0 ok as first
static void game_generate_secret(GameModel* model) {
    bool used[10] = {false};

    for(uint8_t i = 0; i < SECRET_LENGTH; i++) {
        uint8_t random_byte;
        uint8_t digit;

        do {
            furi_hal_random_fill_buf(&random_byte, sizeof(random_byte));
            digit = (uint8_t)(random_byte % 10U);
        } while(used[digit]);

        model->secret[i] = digit;
        used[digit] = true;
    }
}

static void game_model_reset(GameModel* model) {
    memset(model, 0, sizeof(GameModel));

    model->selected_key = KeyDigit0;
    game_generate_secret(model);

    FURI_LOG_D(
        "HTN",
        "Secret: %u%u%u%u",
        model->secret[0],
        model->secret[1],
        model->secret[2],
        model->secret[3]);
}

static void game_reset(App* app) {
    GameModel* model = view_get_model(app->game_view);
    game_model_reset(model);
    view_commit_model(app->game_view, true);
}

static void game_score_guess(
    const GameModel* model,
    const uint8_t guess[SECRET_LENGTH],
    uint8_t* bullseyes,
    uint8_t* hits) {
    *bullseyes = 0;
    *hits = 0;

    for(uint8_t guess_index = 0; guess_index < SECRET_LENGTH; guess_index++) {
        if(guess[guess_index] == model->secret[guess_index]) {
            (*bullseyes)++;
            continue;
        }

        for(uint8_t secret_index = 0; secret_index < SECRET_LENGTH; secret_index++) {
            if(guess[guess_index] == model->secret[secret_index]) {
                (*hits)++;
                break;
            }
        }
    }
}

static void game_add_digit(GameModel* model, uint8_t digit) {
    if(model->current_length >= SECRET_LENGTH || model->digit_used[digit]) {
        return;
    }

    model->current_guess[model->current_length] = digit;
    model->current_length++;
    model->digit_used[digit] = true;
}

static void game_remove_digit(GameModel* model) {
    if(model->current_length == 0) {
        return;
    }

    model->current_length--;
    uint8_t removed_digit = model->current_guess[model->current_length];
    model->digit_used[removed_digit] = false;
}

static void game_submit_guess(GameModel* model) {
    if(model->current_length != SECRET_LENGTH || model->guess_count >= MAX_GUESSES) {
        return;
    }

    GuessResult* result = &model->guesses[model->guess_count];

    memcpy(result->digits, model->current_guess, SECRET_LENGTH);
    game_score_guess(model, result->digits, &result->bullseyes, &result->hits);

    model->guess_count++;

    if(result->bullseyes == SECRET_LENGTH) {
        model->game_won = true;
        model->game_over = true;
        model->secret_revealed = true;
    } else if(model->guess_count >= MAX_GUESSES) {
        model->game_over = true;
        model->secret_revealed = true;
    }

    memset(model->current_guess, 0, sizeof(model->current_guess));
    memset(model->digit_used, 0, sizeof(model->digit_used));
    model->current_length = 0;

    if(model->game_over) {
        model->selected_key = KeyGiveUp;
    } else {
        model->selected_key = KeyDigit0;
    }
}

/*
 * Navigation map:
 *
 *   0  1  2
 *   3  4  5
 *   6  7  8
 *   9  <  OK          GIVE UP
 */

static GameKey game_move_key_raw(GameKey key, InputKey direction) {
    switch(direction) {
    case InputKeyLeft:
        switch(key) {
        case KeyDigit0:
        case KeyDigit3:
        case KeyDigit6:
        case KeyDigit9:
            return key;
        case KeyGiveUp:
            return KeySubmit;
        default:
            return (GameKey)(key - 1);
        }

    case InputKeyRight:
        switch(key) {
        case KeyDigit2:
        case KeyDigit5:
        case KeyDigit8:
            return key;
        case KeySubmit:
            return KeyGiveUp;
        case KeyGiveUp:
            return key;
        default:
            return (GameKey)(key + 1);
        }

    case InputKeyUp:
        switch(key) {
        case KeyDigit0:
        case KeyDigit1:
        case KeyDigit2:
            return key;

        case KeyDigit3:
        case KeyDigit4:
        case KeyDigit5:
        case KeyDigit6:
        case KeyDigit7:
        case KeyDigit8:
        case KeyDigit9:
        case KeyBackspace:
        case KeySubmit:
            return (GameKey)(key - 3);

        case KeyGiveUp:
            return KeyDigit8;

        default:
            return key;
        }

    case InputKeyDown:
        switch(key) {
        case KeyDigit0:
        case KeyDigit1:
        case KeyDigit2:
        case KeyDigit3:
        case KeyDigit4:
        case KeyDigit5:
            return (GameKey)(key + 3);

        case KeyDigit6:
            return KeyDigit9;

        case KeyDigit7:
            return KeyBackspace;

        case KeyDigit8:
            return KeySubmit;

        case KeyDigit9:
        case KeyBackspace:
        case KeySubmit:
            return key;

        case KeyGiveUp:
            return key;

        default:
            return key;
        }

    default:
        return key;
    }
}

static void game_move_selection(GameModel* model, InputKey direction) {
    GameKey original = model->selected_key;
    GameKey candidate = original;

    /*
     * Hide used digits and unused actions asneeded
     */
    for(uint8_t attempt = 0; attempt < 14; attempt++) {
        candidate = game_move_key_raw(candidate, direction);

        if(candidate == original) {
            break;
        }

        if(game_key_is_enabled(model, candidate)) {
            model->selected_key = candidate;
            return;
        }
    }
}

/* ---------- Drawing ---------- */

static void four_digits_to_text(const uint8_t digits[SECRET_LENGTH], char text[5]) {
    for(uint8_t i = 0; i < SECRET_LENGTH; i++) {
        text[i] = (char)('0' + digits[i]);
    }
    text[4] = '\0';
}


static void draw_inverse_text(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t height,
    const char* text) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, x, y, width, height);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, x + 2, y + height - 2, text);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_key(
    Canvas* canvas,
    const GameModel* model,
    GameKey key,
    int32_t x,
    int32_t baseline_y,
    const char* label,
    uint8_t width) {
    /*
     * used digits and controls are not drawn.
     */
    if(!game_key_is_enabled(model, key)) {
        return;
    }

    bool selected = model->selected_key == key;

    if(selected) {
        canvas_draw_box(canvas, x - 2, baseline_y - 10, width, 12);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, x, baseline_y, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_str(canvas, x, baseline_y, label);
    }
}

static void game_draw_secret(Canvas* canvas, const GameModel* model) {
    char secret_text[5];

    if(TEST_MODE || model->secret_revealed) {
        four_digits_to_text(model->secret, secret_text);
    } else {
        memcpy(secret_text, "????", sizeof(secret_text));
    }

    canvas_set_font(canvas, FontPrimary);
    draw_inverse_text(canvas, 96, 0, 28, 11, secret_text);
}

static void game_draw_current_guess(Canvas* canvas, const GameModel* model) {
    char text[5] = {'_', '_', '_', '_', '\0'};

    for(uint8_t i = 0; i < model->current_length; i++) {
        text[i] = (char)('0' + model->current_guess[i]);
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 39, 9, text);
}


static void game_draw_history_line(
    Canvas* canvas,
    const GuessResult* result,
    int32_t x,
    int32_t y) {
    char line[8];

    line[0] = (char)('0' + result->digits[0]);
    line[1] = (char)('0' + result->digits[1]);
    line[2] = (char)('0' + result->digits[2]);
    line[3] = (char)('0' + result->digits[3]);
    line[4] = '-';
    line[5] = (char)('0' + result->bullseyes);
    line[6] = (char)('0' + result->hits);
    line[7] = '\0';

    canvas_draw_str(canvas, x, y, line);
}

/* end game history */
static void game_draw_history(Canvas* canvas, const GameModel* model) {
    canvas_set_font(canvas, FontKeyboard);

    /*
     * Draw each history column independently:
     *   guesses 1-5 -> left column
     *   guesses 6-9 -> right column
     *
     */
    uint8_t left_count = model->guess_count;
    if(left_count > 5) {
        left_count = 5;
    }

    for(uint8_t i = 0; i < left_count; i++) {
        game_draw_history_line(canvas, &model->guesses[i], 38, 20 + (i * 10));
    }

    if(model->guess_count > 5) {
        uint8_t right_count = model->guess_count - 5;
        if(right_count > 4) {
            right_count = 4;
        }

        for(uint8_t i = 0; i < right_count; i++) {
            game_draw_history_line(canvas, &model->guesses[i + 5], 84, 20 + (i * 10));
        }
    }
}

static void game_draw_end_face(Canvas* canvas, const GameModel* model) {
    canvas_draw_icon(
        canvas, 4, 24, model->game_won ? &I_happy27x27 : &I_sad27x27);
}

static void game_draw_keypad(Canvas* canvas, const GameModel* model) {
    if(model->game_over) {
        game_draw_end_face(canvas, model);

        /*
         * NEW replaces GIVE UP at game end and is automatically activer.
         */
        canvas_set_font(canvas, FontPrimary);
        draw_key(canvas, model, KeyGiveUp, 92, 62, "NEW", 29);
        return;
    }

    canvas_set_font(canvas, FontPrimary);

    draw_key(canvas, model, KeyDigit0, 2, 20, "0", 9);
    draw_key(canvas, model, KeyDigit1, 13, 20, "1", 9);
    draw_key(canvas, model, KeyDigit2, 24, 20, "2", 9);

    draw_key(canvas, model, KeyDigit3, 2, 34, "3", 9);
    draw_key(canvas, model, KeyDigit4, 13, 34, "4", 9);
    draw_key(canvas, model, KeyDigit5, 24, 34, "5", 9);

    draw_key(canvas, model, KeyDigit6, 2, 48, "6", 9);
    draw_key(canvas, model, KeyDigit7, 13, 48, "7", 9);
    draw_key(canvas, model, KeyDigit8, 24, 48, "8", 9);

    draw_key(canvas, model, KeyDigit9, 2, 62, "9", 9);
    draw_key(canvas, model, KeyBackspace, 13, 62, "<", 9);

    canvas_set_font(canvas, FontSecondary);
    draw_key(canvas, model, KeySubmit, 23, 62, "OK", 15);

    /*
     * At game end, GIVE UP NEW
     */
    canvas_set_font(canvas, FontPrimary);

    draw_key(canvas, model, KeyGiveUp, 84, 62, "GIVE UP", 43);
}

static void game_draw_end_status(Canvas* canvas, const GameModel* model) {
    const char* message;

    if(!model->game_won) {
        message = "Game over";
    } else if(model->guess_count <= 3) {
        message = "Winner! Mind Reader";
    } else if(model->guess_count <= 4) {
        message = "Winner! Genius";
    } else if(model->guess_count <= 6) {
        message = "Winner! Very Smart";
    } else if(model->guess_count == 7) {
        message = "Winner! Smart";
    } else if(model->guess_count == 8) {
        message = "Winner! Nice";
    } else {
        message = "Winner! Average";
    }

    /*
     * canvas_draw_str uses a text baseline, so when y=8, it places the visible text
     * at the top-left edge of the screen without covering the guess history.
     */
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 8, message);
}

static void game_draw_confirmation(Canvas* canvas, const GameModel* model) {
    /*
        quit game and give up conformation
     */
    const int32_t box_x = 25;
    const int32_t box_y = 13;
    const int32_t box_w = 78;
    const int32_t box_h = 38;

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, box_x, box_y, box_w, box_h);

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, box_x, box_y, box_w, box_h);

    canvas_set_font(canvas, FontPrimary);
    const char* title = model->prompt == GamePromptGiveUp ? "Give up?" : "Quit Game";
    canvas_draw_str(canvas, 64 - canvas_string_width(canvas, title) / 2, 27, title);

    canvas_set_font(canvas, FontSecondary);

    if(model->prompt_yes_selected) {
        draw_inverse_text(canvas, 36, 34, 18, 11, "Yes");
        canvas_draw_str(canvas, 74, 43, "No");
    } else {
        canvas_draw_str(canvas, 38, 43, "Yes");
        draw_inverse_text(canvas, 67, 34, 16, 11, "No");
    }
}

static void game_draw_callback(Canvas* canvas, void* model_ptr) {
    const GameModel* model = model_ptr;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    game_draw_secret(canvas, model);

    if(model->game_over) {
        game_draw_end_status(canvas, model);
    } else {
        game_draw_current_guess(canvas, model);
    }

    game_draw_keypad(canvas, model);
    game_draw_history(canvas, model);

    if(model->prompt != GamePromptNone) {
        game_draw_confirmation(canvas, model);
    }
}

/* ---------- Input ---------- */

static void game_activate_selected_key(App* app, GameModel* model) {
    GameKey key = model->selected_key;

    if(!game_key_is_enabled(model, key)) {
        return;
    }

    if(key <= KeyDigit9) {
        game_add_digit(model, (uint8_t)key);

        /*
         * Once four digits are entered, all digit keys are disabled and ok becomes active
         */
        if(model->current_length == SECRET_LENGTH) {
            model->selected_key = KeySubmit;
        } else {
            /*
             * Select the next digit that's not used and is active
             */
            for(uint8_t i = 1; i <= 10; i++) {
                GameKey next_key = (GameKey)((key + i) % 10);

                if(game_key_is_enabled(model, next_key)) {
                    model->selected_key = next_key;
                    break;
                }
            }
        }
    } else if(key == KeyBackspace) {
        bool removed_fourth_digit = model->current_length == SECRET_LENGTH;

        game_remove_digit(model);

        if(removed_fourth_digit) {
            /*
             * Removing the fourth digit restores unused digits selections so
             */
            model->selected_key = KeyDigit0;
        } else {
            /*
             * For earlier deletions, keep Backspace selected so the user can
             * continue erasing digits without navigating back to it.
             */
            model->selected_key = KeyBackspace;
        }
    } else if(key == KeySubmit) {
        game_submit_guess(model);
    } else if(key == KeyGiveUp) {
        model->prompt = GamePromptGiveUp;
        model->prompt_yes_selected = false;
    }

    UNUSED(app);
}

static bool game_input_callback(InputEvent* event, void* context) {
    App* app = context;

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    GameModel* model = view_get_model(app->game_view);
    bool consumed = true;

    if(model->prompt != GamePromptNone) {
        switch(event->key) {
        case InputKeyLeft:
            /* Yes is on the left side of the confirmation dialog. */
            model->prompt_yes_selected = true;
            break;

        case InputKeyRight:
            /* No is on the right side of the confirmation dialog. */
            model->prompt_yes_selected = false;
            break;

        case InputKeyOk:
            if(event->type != InputTypeShort) {
                break;
            }

            if(model->prompt_yes_selected) {
                if(model->prompt == GamePromptQuit) {
                    model->prompt = GamePromptNone;
                    view_commit_model(app->game_view, false);
                    view_dispatcher_stop(app->view_dispatcher);
                    return true;
                }

                model->secret_revealed = true;
                model->game_over = true;
                model->game_won = false;
            }
            model->prompt = GamePromptNone;
            break;

        case InputKeyBack:
            if(event->type == InputTypeShort) {
                model->prompt = GamePromptNone;
            }
            break;

        default:
            break;
        }

        view_commit_model(app->game_view, true);
        return true;
    }

    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort) {
            model->prompt = GamePromptQuit;
            model->prompt_yes_selected = false;
            view_commit_model(app->game_view, true);
        }
        return true;
    }

    if(model->game_over) {
        /*
         * NEW is automatically selected/active. OK starts a completely fresh
         * game. Hardware Back is handled above and opens the quit prompt.
         */
        model->selected_key = KeyGiveUp;

        if(event->key == InputKeyOk && event->type == InputTypeShort) {
            game_model_reset(model);
        }

        view_commit_model(app->game_view, true);
        return true;
    }

    switch(event->key) {
    case InputKeyLeft:
    case InputKeyRight:
    case InputKeyUp:
    case InputKeyDown:
        game_move_selection(model, event->key);
        break;

    case InputKeyOk:
        if(event->type == InputTypeShort) {
            game_activate_selected_key(app, model);
        }
        break;

    default:
        consumed = false;
        break;
    }

    view_commit_model(app->game_view, consumed);
    return consumed;
}

/* ---------- Game scene ---------- */

static void game_scene_on_enter(void* context) {
    App* app = context;

    game_reset(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, SceneGameView);
}

static bool game_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void game_scene_on_exit(void* context) {
    UNUSED(context);
}

/* ---------- Rules scene ---------- */

static void scene_rules_on_enter(void* context) {
    App* app = context;

    widget_reset(app->widget);

    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        128,
        64,
        "HIT THE NUMBER!\n\n"
        "Guess Flipper's 4-digit\n"
        "number in 9 tries.\n\n"
        "No digit repeats. Zero is\n"
        "allowed, even first.\n\n"
        "Use the D-pad to highlight\n"
        "a digit and press OK to use.\n"
        "Selected digits cannot be\n"
        "used twice in one guess.\n\n"
        "Use < to erase a digit.\n"
        "Submit becomes available\n"
        "after entering 4 digits.\n\n"
        "Example secret: 0597\n\n"
        "Guess: 5291-11\n\n"
        "The first 1 after the - is\n"
        "Bullseyes: right digit in\n"
        "the right position (9).\n\n"
        "The second 1 is Hits: right\n"
        "digit but wrong position (5).\n\n"
        "So guess 5291 gives 1 bullseye"
        "and 1 hit.\n\n"
        "A guess of 1482-00 means\n"
        "none of those four digits\n"
        "are in the secret.\n\n"
        "Get 4 Bullseyes to win!\n\n"
        "Hit Back to return\n"
        "to the game menu.");

    view_dispatcher_switch_to_view(app->view_dispatcher, SceneWidgetView);
}

static bool rules_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void rules_scene_on_exit(void* context) {
    App* app = context;
    widget_reset(app->widget);
}

/* ---------- Scene manager ---------- */

static void (*const scene_on_enter_handlers[])(void*) = {
    main_menu_scene_on_enter,
    game_scene_on_enter,
    scene_rules_on_enter,
};

static bool (*const scene_on_event_handlers[])(void*, SceneManagerEvent) = {
    main_menu_scene_on_event,
    game_scene_on_event,
    rules_scene_on_event,
};

static void (*const scene_on_exit_handlers[])(void*) = {
    main_menu_scene_on_exit,
    game_scene_on_exit,
    rules_scene_on_exit,
};

static const SceneManagerHandlers scene_manager_handlers = {
    .on_enter_handlers = scene_on_enter_handlers,
    .on_event_handlers = scene_on_event_handlers,
    .on_exit_handlers = scene_on_exit_handlers,
    .scene_num = ScenesCount,
};

static bool custom_callback(void* context, uint32_t custom_event) {
    App* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, custom_event);
}

static bool back_event_callback(void* context) {
    App* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

/* ---------- Allocations ---------- */

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));

    app->scene_manager = scene_manager_alloc(&scene_manager_handlers, app);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, back_event_callback);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, SceneSubmenuView, submenu_get_view(app->submenu));

    app->widget = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, SceneWidgetView, widget_get_view(app->widget));

    app->game_view = view_alloc();
    view_allocate_model(
        app->game_view, ViewModelTypeLocking, sizeof(GameModel));
    view_set_context(app->game_view, app);
    view_set_draw_callback(app->game_view, game_draw_callback);
    view_set_input_callback(app->game_view, game_input_callback);

    view_dispatcher_add_view(
        app->view_dispatcher, SceneGameView, app->game_view);

    return app;
}

static void app_free(App* app) {
    furi_assert(app);

    view_dispatcher_remove_view(app->view_dispatcher, SceneSubmenuView);
    view_dispatcher_remove_view(app->view_dispatcher, SceneWidgetView);
    view_dispatcher_remove_view(app->view_dispatcher, SceneGameView);

    view_free(app->game_view);
    widget_free(app->widget);
    submenu_free(app->submenu);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    free(app);
}

/* ---------- Application entry point ---------- */

int32_t hit_the_number_app(void* p) {
    UNUSED(p);

    App* app = app_alloc();

    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(
        app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);

    scene_manager_next_scene(app->scene_manager, SceneMainMenu);
    view_dispatcher_run(app->view_dispatcher);

    app_free(app);
    furi_record_close(RECORD_GUI);

    return 0;
}