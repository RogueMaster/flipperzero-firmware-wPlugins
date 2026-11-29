#include <gui/canvas.h>
#include "screens.h"

#define HELP_VISIBLE_LINES 6

static uint8_t help_scroll;

void screen_help_reset(void) {
    help_scroll = 0;
}

static const char* const HELP_LINES[] = {
    "COBALT DUNGEON ZERO",
    "by Thomas Hunter II",
    "",
    "D-PAD: move one tile.",
    "Walk into an enemy to",
    "attack and kill it.",
    "",
    "OK TAP: wait one turn.",
    "OK HOLD 1s: use bomb.",
    "BMB flashes at 1s.",
    "Bombs kill nearby enemies.",
    "",
    "Enemies blink before acting.",
    "Mushrooms alternate turns.",
    "Eyeballs turn or move.",
    "Skeletons act every turn.",
    "",
    "Spike traps cycle phases.",
    "Blinking traps fire at",
    "the start of next turn.",
    "",
    "Kills build a COMBO",
    "that multiplies score.",
    "Every 4th combo earns",
    "another bomb.",
    "",
    "BACK: open quit prompt.",
    "",
    "HIGH SCORES:",
    "UP/DOWN: pages.",
    "RIGHT: delete scores.",
    "OK/BACK: go back.",
};

void screen_help_draw(Canvas* c, AppState* app, uint32_t now) {
    UNUSED(app);
    UNUSED(now);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, SCREEN_TITLE_Y, AlignCenter, AlignCenter, "Help");
    canvas_set_font(c, FontSecondary);

    size_t total = sizeof(HELP_LINES) / sizeof(HELP_LINES[0]);
    for (uint8_t row = 0; row < HELP_VISIBLE_LINES; row++) {
        size_t index = help_scroll + row;
        if (index >= total) break;
        canvas_draw_str(c, 6, 22 + (int)row * 8, HELP_LINES[index]);
    }
}

void screen_help_input(AppState* app, const InputEvent* e, uint32_t now) {
    UNUSED(now);
    if (is_press(e) && (e->key == InputKeyBack || e->key == InputKeyOk)) {
        app_set_screen(app, ScreenMenu);
        return;
    }

    if (!is_press_or_repeat(e)) return;

    size_t total = sizeof(HELP_LINES) / sizeof(HELP_LINES[0]);
    size_t max_scroll = total > HELP_VISIBLE_LINES ? total - HELP_VISIBLE_LINES : 0;

    if (e->key == InputKeyUp && help_scroll > 0) {
        help_scroll--;
    } else if (e->key == InputKeyDown && help_scroll < max_scroll) {
        help_scroll++;
    }
}
