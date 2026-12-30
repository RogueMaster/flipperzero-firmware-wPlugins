#include "ir_storage.h"
#include "screen_main.h"
#include "ui_helpers.h"

#include <string.h>

#define MAIN_BTN_Y_OFFSET 2

typedef struct {
    const char* name;
    int8_t up;
    int8_t down;
    int8_t left;
    int8_t right;
    bool repeats; /* Holding OK keeps sending */
} MainButtonMeta;

static const MainButtonMeta main_buttons[MainBtnCount] = {
    [MainBtnPower] = {"Power", MainBtnPower, MainBtnChNext, MainBtnPower, MainBtnMute, false},
    [MainBtnMute] = {"Mute", MainBtnMute, MainBtnVolUp, MainBtnPower, MainBtnMute, false},
    [MainBtnChNext] = {"Ch_next", MainBtnPower, MainBtnChPrev, MainBtnChNext, MainBtnVolUp, true},
    [MainBtnVolUp] = {"Vol_up", MainBtnMute, MainBtnVolDn, MainBtnChNext, MainBtnVolUp, true},
    [MainBtnChPrev] = {"Ch_prev", MainBtnChNext, MainBtnMenu, MainBtnChPrev, MainBtnVolDn, true},
    [MainBtnVolDn] = {"Vol_dn", MainBtnVolUp, MainBtnNav, MainBtnChPrev, MainBtnVolDn, true},
    [MainBtnMenu] = {"Menu", MainBtnChPrev, MainBtnMenu, MainBtnMenu, MainBtnNav, false},
    [MainBtnNav] = {"Nav", MainBtnVolDn, MainBtnNav, MainBtnMenu, MainBtnNav, false},
};

bool screen_main_uses_signal(const char* name) {
    for(size_t i = 0; i < MainBtnCount; i++) {
        if(i == MainBtnMenu || i == MainBtnNav) continue; /* These only switch screens */
        if(strcmp(main_buttons[i].name, name) == 0) return true;
    }
    return false;
}

typedef struct {
    int32_t x;
    int32_t y;
    int32_t press; /* Extra icon offset while pressed */
    bool sel;
    bool prs;
} MainButtonView;

static MainButtonView main_button_view(const SweetIrState* state, MainButton btn) {
    UiOffset jiggle = state->edit_mode ? ui_jiggle_offset(btn) : (UiOffset){0, 0};
    bool sel = (state->main_selected == btn);
    bool prs = sel && state->ok_pressed;
    return (MainButtonView){
        .x = jiggle.x,
        .y = jiggle.y + MAIN_BTN_Y_OFFSET,
        .press = prs ? 1 : 0,
        .sel = sel,
        .prs = prs,
    };
}

static void
    draw_unassigned(Canvas* canvas, MainButton btn, MainButtonView v, int32_t x, int32_t y) {
    if(!ir_storage_has_button(main_buttons[btn].name)) {
        ui_draw_unassigned_dot(canvas, x + v.x, y + v.y + v.press, v.sel);
    }
}

void screen_main_draw(Canvas* canvas, const SweetIrState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    char remote_name[16];
    ir_storage_get_name(remote_name, sizeof(remote_name));
    canvas_draw_str_aligned(canvas, 32, 13, AlignCenter, AlignBottom, remote_name);

    const int32_t oy = MAIN_BTN_Y_OFFSET;

    MainButtonView v = main_button_view(state, MainBtnPower);
    ui_draw_rbutton_bg(canvas, 6 + v.x, 19 + v.y, 21, 20, v.sel, v.prs);
    ui_draw_power_icon(canvas, 16 + v.x, 29 + v.y + v.press, v.sel);
    draw_unassigned(canvas, MainBtnPower, v, 23, 35);

    v = main_button_view(state, MainBtnMute);
    ui_draw_rbutton_bg(canvas, 37 + v.x, 19 + v.y, 21, 20, v.sel, v.prs);
    ui_draw_mute_icon(canvas, 47 + v.x, 29 + v.y + v.press, v.sel);
    draw_unassigned(canvas, MainBtnMute, v, 54, 35);

    canvas_set_color(canvas, ColorBlack);
    ui_draw_tiny_str_centered(canvas, 16, 43 + oy, "POWER");
    ui_draw_tiny_str_centered(canvas, 47, 43 + oy, "MUTE");

    v = main_button_view(state, MainBtnChNext);
    ui_draw_chevron_button(canvas, 3 + v.x, 53 + v.y, 26, 18, true, v.sel, v.prs);
    ui_draw_arrow_icon(canvas, 16 + v.x, 63 + v.y + v.press, '^');
    draw_unassigned(canvas, MainBtnChNext, v, 23, 67);

    v = main_button_view(state, MainBtnVolUp);
    ui_draw_chevron_button(canvas, 35 + v.x, 53 + v.y, 26, 18, true, v.sel, v.prs);
    ui_draw_plus_icon(canvas, 48 + v.x, 63 + v.y + v.press);
    draw_unassigned(canvas, MainBtnVolUp, v, 55, 67);

    canvas_set_color(canvas, ColorBlack);
    ui_draw_tiny_str_centered(canvas, 16, 77 + oy, "CHANNEL");
    ui_draw_tiny_str_centered(canvas, 48, 77 + oy, "VOLUME");

    v = main_button_view(state, MainBtnChPrev);
    ui_draw_chevron_button(canvas, 3 + v.x, 86 + v.y, 26, 18, false, v.sel, v.prs);
    ui_draw_arrow_icon(canvas, 16 + v.x, 93 + v.y + v.press, 'v');
    draw_unassigned(canvas, MainBtnChPrev, v, 22, 93);

    v = main_button_view(state, MainBtnVolDn);
    ui_draw_chevron_button(canvas, 35 + v.x, 86 + v.y, 26, 18, false, v.sel, v.prs);
    ui_draw_minus_icon(canvas, 48 + v.x, 93 + v.y + v.press);
    draw_unassigned(canvas, MainBtnVolDn, v, 54, 93);

    bool sel_menu = (state->main_selected == MainBtnMenu);
    bool prs_menu = sel_menu && state->ok_pressed;
    bool sel_nav = (state->main_selected == MainBtnNav);
    bool prs_nav = sel_nav && state->ok_pressed;

    ui_draw_rbutton_bg(canvas, 2, 114, 29, 11, sel_menu, prs_menu);
    ui_draw_tiny_str_centered(
        canvas, 16, 117 + (prs_menu ? 1 : 0), state->edit_mode ? "DONE" : "MENU");

    ui_draw_rbutton_bg(canvas, 33, 114, 29, 11, sel_nav, prs_nav);
    ui_draw_tiny_str_centered(canvas, 47, 117 + (prs_nav ? 1 : 0), "NAV");
}

bool screen_main_input(SweetIrState* state, InputKey key, InputType type) {
    const MainButtonMeta* meta = &main_buttons[state->main_selected];

    if(key == InputKeyOk && type != InputTypeShort) {
        if(meta->repeats && !state->edit_mode) {
            state->pending_ir_button = meta->name;
            state->pending_ir_force_learn = false;
        }
        return true;
    }
    if(type == InputTypeLong) return true;

    switch(key) {
    case InputKeyUp:
        state->main_selected = (MainButton)meta->up;
        break;
    case InputKeyDown:
        state->main_selected = (MainButton)meta->down;
        break;
    case InputKeyLeft:
        state->main_selected = (MainButton)meta->left;
        break;
    case InputKeyRight:
        state->main_selected = (MainButton)meta->right;
        break;
    case InputKeyOk:
        if(state->main_selected == MainBtnNav) {
            state->screen = ScreenNav;
            state->ok_pressed = false;
        } else if(state->main_selected == MainBtnMenu) {
            if(state->edit_mode) {
                state->edit_mode = false;
            } else {
                state->screen = ScreenMenu;
            }
            state->ok_pressed = false;
        } else {
            state->pending_ir_button = meta->name;
            state->pending_ir_force_learn = state->edit_mode;
        }
        break;
    case InputKeyBack:
        /* Ignore repeats: Back may still be held from leaving another screen. */
        if(type != InputTypeShort) break;
        if(!state->edit_mode) return false;
        state->edit_mode = false;
        break;
    default:
        break;
    }
    return true;
}
