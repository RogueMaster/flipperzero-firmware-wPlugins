#include <gui/canvas.h>
#include "screens.h"

static uint8_t menu_index;

static const char* const MENU_OPTIONS[] = {
    "Start Game",
    "High Scores",
    "Help",
    "Exit",
};

void screen_main_menu_draw(Canvas* c, AppState* app, uint32_t now) {
    UNUSED(app);
    UNUSED(now);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(
        c, 64, SCREEN_TITLE_Y, AlignCenter, AlignCenter, "Cobalt Dungeon Zero");
    canvas_set_font(c, FontSecondary);

    for(size_t i = 0; i < sizeof(MENU_OPTIONS) / sizeof(MENU_OPTIONS[0]); i++) {
        int y = 22 + (int)i * 11;
        if(i == menu_index) {
            canvas_set_color(c, ColorBlack);
            canvas_draw_box(c, 18, y - 7, 92, 13);
            canvas_set_color(c, ColorWhite);
        } else {
            canvas_set_color(c, ColorBlack);
        }
        canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignCenter, MENU_OPTIONS[i]);
    }

    canvas_set_color(c, ColorBlack);
}

void screen_main_menu_input(AppState* app, const InputEvent* e, uint32_t now) {
    UNUSED(now);
    if(!is_press(e)) return;

    if(e->key == InputKeyBack) {
        app->exit_requested = true;
        return;
    }

    if(e->key == InputKeyUp) {
        menu_index = (menu_index + 3) % 4;
    } else if(e->key == InputKeyDown) {
        menu_index = (menu_index + 1) % 4;
    } else if(e->key == InputKeyOk) {
        switch(menu_index) {
        case 0:
            screen_gameplay_start(app);
            break;
        case 1:
            app_set_screen(app, ScreenHighScores);
            break;
        case 2:
            app_set_screen(app, ScreenHelp);
            break;
        case 3:
            app->exit_requested = true;
            break;
        default:
            break;
        }
    }
}
