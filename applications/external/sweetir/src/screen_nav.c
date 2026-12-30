#include "ir_storage.h"
#include "screen_nav.h"
#include "ui_helpers.h"

#include <string.h>

#define NAV_BTN_Y_OFFSET 4

typedef struct {
    const char* label;
    int8_t up;
    int8_t down;
    int8_t left;
    int8_t right;
    uint8_t jiggle_phase; /* Neighbours differ by 1 to keep them from colliding */
    bool repeats; /* Holding OK keeps sending */
} NavButtonMeta;

static const NavButtonMeta nav_buttons[NavBtnCount] = {
    [NavBtnUp] = {"Up", NavBtnUp, NavBtnOk, NavBtnLeft, NavBtnRight, 1, true},
    [NavBtnLeft] = {"Left", NavBtnUp, NavBtnMenu, NavBtnLeft, NavBtnOk, 1, true},
    [NavBtnOk] = {"Ok", NavBtnUp, NavBtnDown, NavBtnLeft, NavBtnRight, 2, false},
    [NavBtnRight] = {"Right", NavBtnUp, NavBtnSource, NavBtnOk, NavBtnRight, 3, true},
    [NavBtnDown] = {"Down", NavBtnOk, NavBtnBack, NavBtnMenu, NavBtnSource, 3, true},
    [NavBtnMenu] = {"Menu", NavBtnLeft, NavBtnMenu, NavBtnMenu, NavBtnBack, 3, false},
    [NavBtnBack] = {"Back", NavBtnDown, NavBtnBack, NavBtnMenu, NavBtnSource, 4, false},
    [NavBtnSource] = {"Input", NavBtnRight, NavBtnSource, NavBtnBack, NavBtnSource, 5, false},
};

bool screen_nav_uses_signal(const char* name) {
    for(size_t i = 0; i < NavBtnCount; i++) {
        if(strcmp(nav_buttons[i].label, name) == 0) return true;
    }
    return false;
}

static UiOffset nav_button_offset(const SweetIrState* state, NavButton btn) {
    UiOffset offset = {0, 0};
    if(state->edit_mode) offset = ui_jiggle_offset(nav_buttons[btn].jiggle_phase);
    offset.y += NAV_BTN_Y_OFFSET;
    return offset;
}

void screen_nav_draw(Canvas* canvas, const SweetIrState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    char remote_name[16];
    ir_storage_get_name(remote_name, sizeof(remote_name));
    canvas_draw_str_aligned(canvas, 32, 13, AlignCenter, AlignBottom, remote_name);

    UiOffset o = nav_button_offset(state, NavBtnUp);
    bool sel = (state->nav_selected == NavBtnUp);
    bool prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 23 + o.x, 20 + o.y, 18, 18, sel, prs);
    ui_draw_arrow_icon(canvas, 32 + o.x, 29 + o.y + (prs ? 1 : 0), '^');
    if(!ir_storage_has_button(nav_buttons[NavBtnUp].label)) {
        ui_draw_unassigned_dot(canvas, 37 + o.x, 34 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnLeft);
    sel = (state->nav_selected == NavBtnLeft);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 2 + o.x, 41 + o.y, 18, 18, sel, prs);
    ui_draw_arrow_icon(canvas, 10 + o.x, 50 + o.y + (prs ? 1 : 0), '<');
    if(!ir_storage_has_button(nav_buttons[NavBtnLeft].label)) {
        ui_draw_unassigned_dot(canvas, 16 + o.x, 55 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnOk);
    sel = (state->nav_selected == NavBtnOk);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 23 + o.x, 41 + o.y, 18, 18, sel, prs);
    ui_draw_tiny_str_centered(canvas, 32 + o.x, 48 + o.y + (prs ? 1 : 0), "OK");
    if(!ir_storage_has_button(nav_buttons[NavBtnOk].label)) {
        ui_draw_unassigned_dot(canvas, 37 + o.x, 55 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnRight);
    sel = (state->nav_selected == NavBtnRight);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 44 + o.x, 41 + o.y, 18, 18, sel, prs);
    ui_draw_arrow_icon(canvas, 53 + o.x, 50 + o.y + (prs ? 1 : 0), '>');
    if(!ir_storage_has_button(nav_buttons[NavBtnRight].label)) {
        ui_draw_unassigned_dot(canvas, 58 + o.x, 55 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnDown);
    sel = (state->nav_selected == NavBtnDown);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 23 + o.x, 62 + o.y, 18, 18, sel, prs);
    ui_draw_arrow_icon(canvas, 32 + o.x, 71 + o.y + (prs ? 1 : 0), 'v');
    if(!ir_storage_has_button(nav_buttons[NavBtnDown].label)) {
        ui_draw_unassigned_dot(canvas, 37 + o.x, 76 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnMenu);
    sel = (state->nav_selected == NavBtnMenu);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 2 + o.x, 86 + o.y, 18, 18, sel, prs);
    ui_draw_hamburger_icon(canvas, 11 + o.x, 95 + o.y + (prs ? 1 : 0));
    if(!ir_storage_has_button(nav_buttons[NavBtnMenu].label)) {
        ui_draw_unassigned_dot(canvas, 16 + o.x, 100 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnBack);
    sel = (state->nav_selected == NavBtnBack);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 23 + o.x, 86 + o.y, 18, 18, sel, prs);
    ui_draw_return_icon(canvas, 32 + o.x, 95 + o.y + (prs ? 1 : 0));
    if(!ir_storage_has_button(nav_buttons[NavBtnBack].label)) {
        ui_draw_unassigned_dot(canvas, 37 + o.x, 100 + o.y + (prs ? 1 : 0), sel);
    }

    o = nav_button_offset(state, NavBtnSource);
    sel = (state->nav_selected == NavBtnSource);
    prs = sel && state->ok_pressed;
    ui_draw_rbutton_bg(canvas, 44 + o.x, 86 + o.y, 18, 18, sel, prs);
    ui_draw_source_icon(canvas, 53 + o.x, 95 + o.y + (prs ? 1 : 0));
    if(!ir_storage_has_button(nav_buttons[NavBtnSource].label)) {
        ui_draw_unassigned_dot(canvas, 58 + o.x, 100 + o.y + (prs ? 1 : 0), sel);
    }

    canvas_set_color(canvas, ColorBlack);
    ui_draw_return_icon(canvas, 12, 121);
    ui_draw_tiny_str_left(canvas, 19, 119, "TO REMOTE");
}

void screen_nav_input(SweetIrState* state, InputKey key, InputType type) {
    const NavButtonMeta* meta = &nav_buttons[state->nav_selected];

    if(key == InputKeyOk && type != InputTypeShort) {
        if(meta->repeats && !state->edit_mode) {
            state->pending_ir_button = meta->label;
            state->pending_ir_force_learn = false;
        }
        return;
    }
    if(type == InputTypeLong) return;

    switch(key) {
    case InputKeyUp:
        state->nav_selected = (NavButton)meta->up;
        break;
    case InputKeyDown:
        state->nav_selected = (NavButton)meta->down;
        break;
    case InputKeyLeft:
        state->nav_selected = (NavButton)meta->left;
        break;
    case InputKeyRight:
        state->nav_selected = (NavButton)meta->right;
        break;
    case InputKeyOk:
        state->pending_ir_button = meta->label;
        state->pending_ir_force_learn = state->edit_mode;
        break;
    case InputKeyBack:
        state->screen = ScreenMain;
        state->ok_pressed = false;
        break;
    default:
        break;
    }
}
