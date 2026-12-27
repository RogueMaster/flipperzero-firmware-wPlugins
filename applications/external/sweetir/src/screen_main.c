#include "ir_storage.h"
#include "screen_main.h"
#include "ui_helpers.h"

#define MAIN_BTN_Y_OFFSET 2

typedef struct {
    const char* name;
    int8_t up;
    int8_t down;
    int8_t left;
    int8_t right;
} MainButtonMeta;

static const MainButtonMeta main_buttons[MainBtnCount] = {
    [MainBtnPower] = {"Power", MainBtnPower, MainBtnChNext, MainBtnPower, MainBtnMute},
    [MainBtnMute] = {"Mute", MainBtnMute, MainBtnVolUp, MainBtnPower, MainBtnMute},
    [MainBtnChNext] = {"Ch_next", MainBtnPower, MainBtnChPrev, MainBtnChNext, MainBtnVolUp},
    [MainBtnVolUp] = {"Vol_up", MainBtnMute, MainBtnVolDn, MainBtnChNext, MainBtnVolUp},
    [MainBtnChPrev] = {"Ch_prev", MainBtnChNext, MainBtnMenu, MainBtnChPrev, MainBtnVolDn},
    [MainBtnVolDn] = {"Vol_dn", MainBtnVolUp, MainBtnNav, MainBtnChPrev, MainBtnVolDn},
    [MainBtnMenu] = {"Menu", MainBtnChPrev, MainBtnMenu, MainBtnMenu, MainBtnNav},
    [MainBtnNav] = {"Nav", MainBtnVolDn, MainBtnNav, MainBtnMenu, MainBtnNav},
};

void screen_main_draw(Canvas* canvas, const SweetIrState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 32, 13, AlignCenter, AlignBottom, ir_storage_get_name());

    const int32_t oy = MAIN_BTN_Y_OFFSET;

    bool sel_power = (state->main_selected == MainBtnPower);
    bool prs_power = sel_power && state->ok_pressed;
    bool sel_mute = (state->main_selected == MainBtnMute);
    bool prs_mute = sel_mute && state->ok_pressed;

    ui_draw_rbutton_bg(canvas, 6, 19 + oy, 21, 20, sel_power, prs_power);
    ui_draw_power_icon(canvas, 16, 29 + oy + (prs_power ? 1 : 0), sel_power);
    if(!ir_storage_has_button(main_buttons[MainBtnPower].name)) {
        ui_draw_unassigned_dot(canvas, 23, 35 + oy + (prs_power ? 1 : 0), sel_power);
    }

    ui_draw_rbutton_bg(canvas, 37, 19 + oy, 21, 20, sel_mute, prs_mute);
    ui_draw_mute_icon(canvas, 47, 29 + oy + (prs_mute ? 1 : 0), sel_mute);
    if(!ir_storage_has_button(main_buttons[MainBtnMute].name)) {
        ui_draw_unassigned_dot(canvas, 54, 35 + oy + (prs_mute ? 1 : 0), sel_mute);
    }

    canvas_set_color(canvas, ColorBlack);
    ui_draw_tiny_str_centered(canvas, 16, 43 + oy, "POWER");
    ui_draw_tiny_str_centered(canvas, 47, 43 + oy, "MUTE");

    bool sel_ch_next = (state->main_selected == MainBtnChNext);
    bool prs_ch_next = sel_ch_next && state->ok_pressed;
    bool sel_vol_up = (state->main_selected == MainBtnVolUp);
    bool prs_vol_up = sel_vol_up && state->ok_pressed;

    ui_draw_chevron_button(canvas, 3, 53 + oy, 26, 18, true, sel_ch_next, prs_ch_next);
    ui_draw_arrow_icon(canvas, 16, 63 + oy + (prs_ch_next ? 1 : 0), '^');
    if(!ir_storage_has_button(main_buttons[MainBtnChNext].name)) {
        ui_draw_unassigned_dot(canvas, 23, 67 + oy + (prs_ch_next ? 1 : 0), sel_ch_next);
    }

    ui_draw_chevron_button(canvas, 35, 53 + oy, 26, 18, true, sel_vol_up, prs_vol_up);
    ui_draw_plus_icon(canvas, 48, 63 + oy + (prs_vol_up ? 1 : 0));
    if(!ir_storage_has_button(main_buttons[MainBtnVolUp].name)) {
        ui_draw_unassigned_dot(canvas, 55, 67 + oy + (prs_vol_up ? 1 : 0), sel_vol_up);
    }

    canvas_set_color(canvas, ColorBlack);
    ui_draw_tiny_str_centered(canvas, 16, 77 + oy, "CHANNEL");
    ui_draw_tiny_str_centered(canvas, 48, 77 + oy, "VOLUME");

    bool sel_ch_prev = (state->main_selected == MainBtnChPrev);
    bool prs_ch_prev = sel_ch_prev && state->ok_pressed;
    bool sel_vol_dn = (state->main_selected == MainBtnVolDn);
    bool prs_vol_dn = sel_vol_dn && state->ok_pressed;

    ui_draw_chevron_button(canvas, 3, 86 + oy, 26, 18, false, sel_ch_prev, prs_ch_prev);
    ui_draw_arrow_icon(canvas, 16, 93 + oy + (prs_ch_prev ? 1 : 0), 'v');
    if(!ir_storage_has_button(main_buttons[MainBtnChPrev].name)) {
        ui_draw_unassigned_dot(canvas, 22, 93 + oy + (prs_ch_prev ? 1 : 0), sel_ch_prev);
    }

    ui_draw_chevron_button(canvas, 35, 86 + oy, 26, 18, false, sel_vol_dn, prs_vol_dn);
    ui_draw_minus_icon(canvas, 48, 93 + oy + (prs_vol_dn ? 1 : 0));
    if(!ir_storage_has_button(main_buttons[MainBtnVolDn].name)) {
        ui_draw_unassigned_dot(canvas, 54, 93 + oy + (prs_vol_dn ? 1 : 0), sel_vol_dn);
    }

    bool sel_menu = (state->main_selected == MainBtnMenu);
    bool prs_menu = sel_menu && state->ok_pressed;
    bool sel_nav = (state->main_selected == MainBtnNav);
    bool prs_nav = sel_nav && state->ok_pressed;

    ui_draw_rbutton_bg(canvas, 2, 114, 29, 11, sel_menu, prs_menu);
    ui_draw_tiny_str_centered(canvas, 16, 117 + (prs_menu ? 1 : 0), "MENU");

    ui_draw_rbutton_bg(canvas, 33, 114, 29, 11, sel_nav, prs_nav);
    ui_draw_tiny_str_centered(canvas, 47, 117 + (prs_nav ? 1 : 0), "NAV");
}

bool screen_main_input(SweetIrState* state, InputKey key, InputType type) {
    const MainButtonMeta* meta = &main_buttons[state->main_selected];

    if(type == InputTypeLong) {
        if(key == InputKeyOk && state->main_selected != MainBtnNav &&
           state->main_selected != MainBtnMenu) {
            state->pending_ir_button = meta->name;
            state->pending_ir_force_learn = true;
        }
        return true;
    }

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
        if(type != InputTypeShort) break;
        if(state->main_selected == MainBtnNav) {
            state->screen = ScreenNav;
            state->ok_pressed = false;
        } else if(state->main_selected == MainBtnMenu) {
            state->screen = ScreenMenu;
            state->ok_pressed = false;
        } else {
            state->pending_ir_button = meta->name;
            state->pending_ir_force_learn = false;
        }
        break;
    case InputKeyBack:
        return false;
    default:
        break;
    }
    return true;
}
