#include <gui/canvas.h>
#include <stdio.h>
#include "screens.h"

static char initials[4];
static uint8_t initials_index;

static bool asks_for_initials(const AppState* app) {
    return high_scores_qualifies(&app->scores, app->game.score);
}

void screen_game_over_reset(void) {
    initials[0] = 'A';
    initials[1] = 'A';
    initials[2] = 'A';
    initials[3] = '\0';
    initials_index = 0;
}

void screen_game_over_draw(Canvas* c, AppState* app, uint32_t now) {
    UNUSED(now);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 7, AlignCenter, AlignCenter, "Game Over");
    canvas_set_font(c, FontSecondary);

    char score_line[24];
    snprintf(score_line, sizeof(score_line), "SCORE:%lu", (unsigned long)app->game.score);
    canvas_draw_str_aligned(c, 64, 18, AlignCenter, AlignCenter, score_line);

    char cause_line[28];
    snprintf(
        cause_line, sizeof(cause_line), "CAUSE:%s", death_cause_label(app->game.death_cause));
    canvas_draw_str_aligned(c, 64, 28, AlignCenter, AlignCenter, cause_line);

    if (!asks_for_initials(app)) {
        canvas_draw_str_aligned(c, 64, 42, AlignCenter, AlignCenter, "NO SCORE SAVED");
        canvas_draw_str_aligned(c, 64, 56, AlignCenter, AlignCenter, "OK/BACK: CONTINUE");
        return;
    }

    canvas_draw_str_aligned(c, 64, 38, AlignCenter, AlignCenter, "ENTER INITIALS");

    for (uint8_t i = 0; i < 3; i++) {
        int x = 42 + (int)i * 14;
        if (i == initials_index) {
            // Invert the active slot: black background, white letter.
            canvas_set_color(c, ColorBlack);
            canvas_draw_box(c, x, 44, 10, 10);
            canvas_set_color(c, ColorWhite);
        } else {
            canvas_set_color(c, ColorBlack);
        }
        char letter[2] = {initials[i], '\0'};
        canvas_draw_str_aligned(c, x + 5, 49, AlignCenter, AlignCenter, letter);
    }

    canvas_set_color(c, ColorBlack);
    canvas_draw_str_aligned(
        c,
        64,
        59,
        AlignCenter,
        AlignCenter,
        initials_index < 2 ? "OK NEXT  BACK SKIP" : "OK SAVE  BACK SKIP");
}

void screen_game_over_input(AppState* app, const InputEvent* e, uint32_t now) {
    UNUSED(now);
    if (is_press(e) && e->key == InputKeyBack) {
        app_set_screen(app, ScreenMenu);
        return;
    }

    if (!asks_for_initials(app)) {
        if (is_press(e) && e->key == InputKeyOk) {
            app_set_screen(app, ScreenMenu);
        }
        return;
    }

    if (e->key == InputKeyOk) {
        if (!is_press(e)) return;

        if (initials_index < 2) {
            initials_index++;
        } else {
            screen_high_scores_add(
                app,
                initials,
                app->game.score,
                app->game.level,
                (uint8_t)app->game.death_cause);
            app_set_screen(app, ScreenMenu);
        }
        return;
    }

    if (!is_press_or_repeat(e)) return;

    if (e->key == InputKeyLeft) {
        initials_index = (initials_index + 2) % 3;
    } else if (e->key == InputKeyRight) {
        initials_index = (initials_index + 1) % 3;
    } else if (e->key == InputKeyUp || e->key == InputKeyDown) {
        char letter = initials[initials_index];
        if (e->key == InputKeyUp) {
            letter = (letter == 'Z') ? 'A' : (char)(letter + 1);
        } else {
            letter = (letter == 'A') ? 'Z' : (char)(letter - 1);
        }
        initials[initials_index] = letter;
    }
}
