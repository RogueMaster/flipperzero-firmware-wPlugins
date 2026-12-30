#include "screen_menu.h"
#include "ui_helpers.h"

static const char* menu_labels[MenuBtnCount] = {
    [MenuBtnNew] = "NEW",
    [MenuBtnLoad] = "LOAD",
    [MenuBtnEdit] = "EDIT",
    [MenuBtnAbout] = "ABOUT",
    [MenuBtnExit] = "EXIT",
};

void screen_menu_draw(Canvas* canvas, const SweetIrState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 32, 13, AlignCenter, AlignBottom, "SweetIR");

    for(int i = 0; i < MenuBtnCount; i++) {
        int32_t y = 22 + i * 18;
        bool sel = (state->menu_selected == (MenuButton)i);
        bool prs = sel && state->ok_pressed;

        ui_draw_rbutton_bg(canvas, 4, y, 56, 15, sel, prs);
        ui_draw_tiny_str_centered(canvas, 32, y + 5 + (prs ? 1 : 0), menu_labels[i]);
    }

    canvas_set_color(canvas, ColorBlack);
    ui_draw_return_icon(canvas, 12, 121);
    ui_draw_tiny_str_left(canvas, 19, 119, "TO REMOTE");
}

void screen_menu_input(SweetIrState* state, InputKey key, InputType type) {
    switch(key) {
    case InputKeyUp:
        if(state->menu_selected > 0) {
            state->menu_selected--;
        }
        break;
    case InputKeyDown:
        if(state->menu_selected + 1 < MenuBtnCount) {
            state->menu_selected++;
        }
        break;
    case InputKeyOk:
        if(type != InputTypeShort) break;
        if(state->menu_selected == MenuBtnNew) {
            state->pending_menu_action = MenuActionNew;
            state->ok_pressed = false;
        } else if(state->menu_selected == MenuBtnLoad) {
            state->pending_menu_action = MenuActionLoad;
            state->ok_pressed = false;
        } else if(state->menu_selected == MenuBtnEdit) {
            state->screen = ScreenMain;
            state->main_selected = MainBtnPower;
            state->edit_mode = true;
            state->ok_pressed = false;
        } else if(state->menu_selected == MenuBtnAbout) {
            state->screen = ScreenAbout;
            state->ok_pressed = false;
        } else if(state->menu_selected == MenuBtnExit) {
            state->pending_menu_action = MenuActionExit;
            state->ok_pressed = false;
        }
        break;
    case InputKeyBack:
        state->screen = ScreenMain;
        state->ok_pressed = false;
        break;
    default:
        break;
    }
}
