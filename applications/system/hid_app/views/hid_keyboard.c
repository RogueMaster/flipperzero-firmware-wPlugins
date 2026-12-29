#include "hid_keyboard.h"
#include <furi.h>
#include <gui/elements.h>
#include <gui/icon_i.h>
#include "../hid.h"
#include "hid_keyboard_layouts.h"
#include "hid_icons.h"

#define TAG "HidKeyboard"

struct HidKeyboard {
    View* view;
    Hid* hid;
};

typedef struct {
    HidKeyboardLevel level;
    bool alt;
    bool ctrl;
    bool gui;
    uint8_t x;
    uint8_t y;
    // Full 16-bit HID code actually sent for the current key press (keycode in
    // the low byte, KEY_MOD_* modifier bits in the high byte). Stored so the
    // matching release clears exactly the same keycode and modifiers.
    uint16_t last_key_code;
    bool ok_pressed;
    bool back_pressed;
    bool connected;
    char layout_badge[8];
    HidKeyboardSymbols symbols;
} HidKeyboardModel;

typedef struct {
    uint8_t width;
    const Icon* icon;
    const Icon* icon_toggled;
    uint8_t value;
} HidKeyboardKey;

typedef struct {
    int8_t x;
    int8_t y;
} HidKeyboardPoint;
// 4 BY 12
#define MARGIN_TOP   0
#define MARGIN_LEFT  3
#define KEY_WIDTH    11
#define KEY_HEIGHT   13
#define KEY_PADDING  -1
#define ROW_COUNT    7
#define COLUMN_COUNT 12
#define SPACE_ROW    5
#define SPACE_COLUMN 3

// 0 width items are not drawn, but their value is used. Keys without an icon
// type a character; HidKeyboardSymbols has what they show.
const HidKeyboardKey hid_keyboard_keyset[ROW_COUNT][COLUMN_COUNT] = {
    {
        {.width = 1, .icon = &I_ButtonF1_5x8, .value = HID_KEYBOARD_F1},
        {.width = 1, .icon = &I_ButtonF2_5x8, .value = HID_KEYBOARD_F2},
        {.width = 1, .icon = &I_ButtonF3_5x8, .value = HID_KEYBOARD_F3},
        {.width = 1, .icon = &I_ButtonF4_5x8, .value = HID_KEYBOARD_F4},
        {.width = 1, .icon = &I_ButtonF5_5x8, .value = HID_KEYBOARD_F5},
        {.width = 1, .icon = &I_ButtonF6_5x8, .value = HID_KEYBOARD_F6},
        {.width = 1, .icon = &I_ButtonF7_5x8, .value = HID_KEYBOARD_F7},
        {.width = 1, .icon = &I_ButtonF8_5x8, .value = HID_KEYBOARD_F8},
        {.width = 1, .icon = &I_ButtonF9_5x8, .value = HID_KEYBOARD_F9},
        {.width = 1, .icon = &I_ButtonF10_5x8, .value = HID_KEYBOARD_F10},
        {.width = 1, .icon = &I_ButtonF11_5x8, .value = HID_KEYBOARD_F11},
        {.width = 1, .icon = &I_ButtonF12_5x8, .value = HID_KEYBOARD_F12},
    },
    {
        {.width = 1, .value = HID_KEYBOARD_1},
        {.width = 1, .value = HID_KEYBOARD_2},
        {.width = 1, .value = HID_KEYBOARD_3},
        {.width = 1, .value = HID_KEYBOARD_4},
        {.width = 1, .value = HID_KEYBOARD_5},
        {.width = 1, .value = HID_KEYBOARD_6},
        {.width = 1, .value = HID_KEYBOARD_7},
        {.width = 1, .value = HID_KEYBOARD_8},
        {.width = 1, .value = HID_KEYBOARD_9},
        {.width = 1, .value = HID_KEYBOARD_0},
        {.width = 2, .icon = &I_backspace_19x11, .value = HID_KEYBOARD_DELETE},
        {.width = 0, .value = HID_KEYBOARD_DELETE},
    },
    {
        {.width = 1, .value = HID_KEYBOARD_Q},
        {.width = 1, .value = HID_KEYBOARD_W},
        {.width = 1, .value = HID_KEYBOARD_E},
        {.width = 1, .value = HID_KEYBOARD_R},
        {.width = 1, .value = HID_KEYBOARD_T},
        {.width = 1, .value = HID_KEYBOARD_Y},
        {.width = 1, .value = HID_KEYBOARD_U},
        {.width = 1, .value = HID_KEYBOARD_I},
        {.width = 1, .value = HID_KEYBOARD_O},
        {.width = 1, .value = HID_KEYBOARD_P},
        {.width = 1, .value = HID_KEYBOARD_OPEN_BRACKET},
        {.width = 1, .value = HID_KEYBOARD_CLOSE_BRACKET},
    },
    {
        {.width = 1, .value = HID_KEYBOARD_A},
        {.width = 1, .value = HID_KEYBOARD_S},
        {.width = 1, .value = HID_KEYBOARD_D},
        {.width = 1, .value = HID_KEYBOARD_F},
        {.width = 1, .value = HID_KEYBOARD_G},
        {.width = 1, .value = HID_KEYBOARD_H},
        {.width = 1, .value = HID_KEYBOARD_J},
        {.width = 1, .value = HID_KEYBOARD_K},
        {.width = 1, .value = HID_KEYBOARD_L},
        {.width = 1, .value = HID_KEYBOARD_SEMICOLON},
        {.width = 2, .icon = &I_Return_10x7, .value = HID_KEYBOARD_RETURN},
        {.width = 0, .value = HID_KEYBOARD_RETURN},
    },
    {
        {.width = 1, .value = HID_KEYBOARD_Z},
        {.width = 1, .value = HID_KEYBOARD_X},
        {.width = 1, .value = HID_KEYBOARD_C},
        {.width = 1, .value = HID_KEYBOARD_V},
        {.width = 1, .value = HID_KEYBOARD_B},
        {.width = 1, .value = HID_KEYBOARD_N},
        {.width = 1, .value = HID_KEYBOARD_M},
        {.width = 1, .value = HID_KEYBOARD_SLASH},
        {.width = 1, .value = HID_KEYBOARD_BACKSLASH},
        {.width = 1, .value = HID_KEYBOARD_GRAVE_ACCENT},
        {.width = 1, .icon = &I_ButtonUp_7x4, .value = HID_KEYBOARD_UP_ARROW},
        {.width = 1, .value = HID_KEYBOARD_MINUS},
    },
    {
        {.width = 1,
         .icon = &I_Shift_inactive_7x9,
         .icon_toggled = &I_Shift_active_7x9,
         .value = HID_KEYBOARD_L_SHIFT},
        {.width = 1, .value = HID_KEYBOARD_COMMA},
        {.width = 1, .value = HID_KEYBOARD_DOT},
        {.width = 4, .value = HID_KEYBOARD_SPACEBAR},
        {.width = 0, .value = HID_KEYBOARD_SPACEBAR},
        {.width = 0, .value = HID_KEYBOARD_SPACEBAR},
        {.width = 0, .value = HID_KEYBOARD_SPACEBAR},
        {.width = 1, .value = HID_KEYBOARD_APOSTROPHE},
        {.width = 1, .value = HID_KEYBOARD_EQUAL_SIGN},
        {.width = 1, .icon = &I_ButtonLeft_4x7, .value = HID_KEYBOARD_LEFT_ARROW},
        {.width = 1, .icon = &I_ButtonDown_7x4, .value = HID_KEYBOARD_DOWN_ARROW},
        {.width = 1, .icon = &I_ButtonRight_4x7, .value = HID_KEYBOARD_RIGHT_ARROW},
    },
    {
        {.width = 2,
         .icon = &I_Ctrl_17x10,
         .icon_toggled = &I_Ctrl_active_17x9,
         .value = HID_KEYBOARD_L_CTRL},
        {.width = 0, .value = HID_KEYBOARD_L_CTRL},
        {.width = 2,
         .icon = &I_Alt_17x10,
         .icon_toggled = &I_Alt_active_17x9,
         .value = HID_KEYBOARD_L_ALT},
        {.width = 0, .value = HID_KEYBOARD_L_ALT},
        {.width = 2,
         .icon = &I_Cmd_17x10,
         .icon_toggled = &I_Cmd_active_17x9,
         .value = HID_KEYBOARD_L_GUI},
        {.width = 0, .value = HID_KEYBOARD_L_GUI},
        {.width = 2, .icon = &I_Tab_17x10, .value = HID_KEYBOARD_TAB},
        {.width = 0, .value = HID_KEYBOARD_TAB},
        {.width = 2, .icon = &I_Esc_17x10, .value = HID_KEYBOARD_ESCAPE},
        {.width = 0, .value = HID_KEYBOARD_ESCAPE},
        {.width = 2, .icon = &I_Del_17x10, .value = HID_KEYBOARD_DELETE_FORWARD},
        {.width = 0, .value = HID_KEYBOARD_DELETE_FORWARD},
    },
};

// Get a key of the on-screen keyboard. European keyboards have one more key next
// to Shift, which takes a place from the space bar.
static HidKeyboardKey hid_keyboard_get_key(const HidKeyboardModel* model, uint8_t x, uint8_t y) {
    if(model->symbols.has_iso_key && y == SPACE_ROW) {
        if(x == SPACE_COLUMN) {
            return (HidKeyboardKey){.width = 1, .value = HID_KEYBOARD_NONUS_BACKSLASH};
        } else if(x == SPACE_COLUMN + 1) {
            return (HidKeyboardKey){.width = 3, .value = HID_KEYBOARD_SPACEBAR};
        }
    }
    return hid_keyboard_keyset[y][x];
}

// Characters that are drawn as an icon because the font's version is hard to
// read at this size.
static const Icon* hid_keyboard_char_icon(uint8_t c) {
    switch(c) {
    case '#':
        return &I_hash_button_9x11;
    case '%':
        return &I_percent_button_9x11;
    case '[':
        return &I_sq_bracket_left_button_9x11;
    case '{':
        return &I_brace_left_button_9x11;
    case ']':
        return &I_sq_bracket_right_button_9x11;
    case '}':
        return &I_brace_right_button_9x11;
    case '/':
        return &I_slash_button_9x11;
    case '\\':
        return &I_backslash_button_9x11;
    case '`':
        return &I_backtick_button_9x11;
    case '_':
        return &I_underscore_button_9x11;
    case '\'':
        return &I_apostrophe_button_9x11;
    case '"':
        return &I_quote_button_9x11;
    case '=':
        return &I_equals_button_9x11;
    default:
        return NULL;
    }
}

static void hid_keyboard_draw_key(
    Canvas* canvas,
    HidKeyboardModel* model,
    uint8_t x,
    uint8_t y,
    HidKeyboardKey key,
    bool selected) {
    if(!key.width) return;

    canvas_set_color(canvas, ColorBlack);
    uint8_t keyWidth = KEY_WIDTH * key.width + KEY_PADDING * (key.width - 1);
    if(selected) {
        // Draw a filled box
        elements_slightly_rounded_box(
            canvas,
            MARGIN_LEFT + x * (KEY_WIDTH + KEY_PADDING),
            MARGIN_TOP + y * (KEY_HEIGHT + KEY_PADDING),
            keyWidth,
            KEY_HEIGHT);
        canvas_set_color(canvas, ColorWhite);
    } else {
        // Draw a framed box
        elements_slightly_rounded_frame(
            canvas,
            MARGIN_LEFT + x * (KEY_WIDTH + KEY_PADDING),
            MARGIN_TOP + y * (KEY_HEIGHT + KEY_PADDING),
            keyWidth,
            KEY_HEIGHT);
    }

    const Icon* key_icon = key.icon;
    uint8_t symbol = 0;

    if(key.icon == NULL) {
        symbol = hid_keyboard_symbols_get(&model->symbols, key.value, model->level);
        key_icon = hid_keyboard_char_icon(symbol);
    } else if(key.value == HID_KEYBOARD_L_SHIFT && model->level == HidKeyboardLevelAltGr) {
        key_icon = &I_AltGr_active_8x6;
    } else if(
        (model->ctrl && key.value == HID_KEYBOARD_L_CTRL) ||
        (model->alt && key.value == HID_KEYBOARD_L_ALT) ||
        (model->level == HidKeyboardLevelShift && key.value == HID_KEYBOARD_L_SHIFT) ||
        (model->gui && key.value == HID_KEYBOARD_L_GUI)) {
        key_icon = key.icon_toggled;
    }

    if(key_icon != NULL) {
        // Draw the icon centered on the button
        canvas_draw_icon(
            canvas,
            MARGIN_LEFT + x * (KEY_WIDTH + KEY_PADDING) + keyWidth / 2 - key_icon->width / 2,
            MARGIN_TOP + y * (KEY_HEIGHT + KEY_PADDING) + KEY_HEIGHT / 2 - key_icon->height / 2,
            key_icon);
    } else if(symbol >= HID_KEYBOARD_SYMBOL_GLYPH) {
        // Glyphs fill the inside of the key
        canvas_draw_xbm(
            canvas,
            MARGIN_LEFT + x * (KEY_WIDTH + KEY_PADDING) + 2,
            MARGIN_TOP + y * (KEY_HEIGHT + KEY_PADDING) + 1,
            HID_KEYBOARD_GLYPH_WIDTH,
            HID_KEYBOARD_GLYPH_HEIGHT,
            hid_keyboard_get_glyph(symbol)->rows);
    } else if(symbol != 0) {
        char key_str[2] = {(char)symbol, '\0'};
        // Small letters and low punctuation look centered one pixel higher
        bool is_low = (symbol >= 'a' && symbol <= 'z') || strchr(";,.-", symbol) != NULL;

        canvas_draw_str_aligned(
            canvas,
            MARGIN_LEFT + x * (KEY_WIDTH + KEY_PADDING) + keyWidth / 2 + 1,
            MARGIN_TOP + y * (KEY_HEIGHT + KEY_PADDING) + KEY_HEIGHT / 2 + (is_low ? 0 : 1),
            AlignCenter,
            AlignCenter,
            key_str);
    }
}

static void hid_keyboard_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    HidKeyboardModel* model = context;

    // Header
#ifdef HID_TRANSPORT_BLE
    if(!model->connected) {
        canvas_draw_icon(canvas, 0, 0, &I_Ble_disconnected_15x15);
        canvas_set_font(canvas, FontPrimary);
        elements_multiline_text_aligned(canvas, 17, 3, AlignLeft, AlignTop, "Keyboard");

        canvas_draw_icon(canvas, 68, 3, &I_Pin_back_arrow_10x8);
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text_aligned(canvas, 127, 4, AlignRight, AlignTop, "Hold to exit");

        elements_multiline_text_aligned(
            canvas, 4, 60, AlignLeft, AlignBottom, "Waiting for Connection...");
        return; // Dont render the keyboard if we are not yet connected
    }
#endif

    canvas_set_font(canvas, FontKeyboard);
    // Start shifting the all keys up if on the next row (Scrolling)
    uint8_t initY = model->y == 0 ? 0 : 1;

    if(model->y > 5) {
        initY = model->y - 4;
    }

    elements_scrollbar(canvas, initY, 3);

    for(uint8_t y = initY; y < ROW_COUNT; y++) {
        uint8_t x = 0;
        for(uint8_t i = 0; i < COLUMN_COUNT; i++) {
            HidKeyboardKey key = hid_keyboard_get_key(model, i, y);
            // Select when the button is hovered
            // Select if the button is hovered within its width
            // Select if back is clicked and its the backspace key
            // Deselect when the button clicked or not hovered
            bool keySelected = (x <= model->x && model->x < (x + key.width)) && y == model->y;
            bool backSelected = model->back_pressed && key.value == HID_KEYBOARD_DELETE;
            hid_keyboard_draw_key(
                canvas,
                model,
                x,
                y - initY,
                key,
                (!model->ok_pressed && keySelected) || backSelected);
            x += key.width;
        }
    }

    // Active keyboard-layout badge (e.g. "US", "DE") drawn as a small inverted
    // tag in the top-right corner. It is on top of the Backspace key, so leave it
    // out when another key is there.
    if(initY == 1 && model->layout_badge[0] != '\0') {
        canvas_set_font(canvas, FontSecondary);
        uint8_t text_width = canvas_string_width(canvas, model->layout_badge);
        uint8_t box_width = text_width + 4;
        uint8_t box_height = 9;
        uint8_t box_x = 128 - box_width;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, box_x, 0, box_width, box_height);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, box_x, 0, box_width, box_height);
        canvas_draw_str_aligned(
            canvas,
            box_x + box_width / 2,
            (box_height + 1) / 2,
            AlignCenter,
            AlignCenter,
            model->layout_badge);
    }
}

static uint8_t hid_keyboard_get_selected_key(HidKeyboardModel* model) {
    return hid_keyboard_get_key(model, model->x, model->y).value;
}

static void hid_keyboard_get_select_key(HidKeyboardModel* model, HidKeyboardPoint delta) {
    // Keep going until a valid spot is found, this allows for nulls and zero width keys in the map
    do {
        const int delta_sum = model->y + delta.y;
        model->y = delta_sum < 0 ? ROW_COUNT - 1 : delta_sum % ROW_COUNT;
    } while(delta.y != 0 && hid_keyboard_get_key(model, model->x, model->y).value == 0);

    do {
        const int delta_sum = model->x + delta.x;
        model->x = delta_sum < 0 ? COLUMN_COUNT - 1 : delta_sum % COLUMN_COUNT;
    } while(delta.x != 0 && hid_keyboard_get_key(model, model->x, model->y).width ==
                                0); // Skip zero width keys, pretend they are one key
}

static void hid_keyboard_modifier_set(Hid* hid, uint16_t keycode, bool is_pressed) {
    if(is_pressed) {
        hid_hal_keyboard_press(hid, keycode);
    } else {
        hid_hal_keyboard_release(hid, keycode);
    }
}

static void hid_keyboard_process(HidKeyboard* hid_keyboard, InputEvent* event) {
    with_view_model(
        hid_keyboard->view,
        HidKeyboardModel * model,
        {
            if(event->key == InputKeyOk) {
                if(event->type == InputTypePress) {
                    model->ok_pressed = true;
                } else if(event->type == InputTypeLong || event->type == InputTypeShort) {
                    model->last_key_code = hid_keyboard_get_selected_key(model);

                    // Toggle the modifier key when clicked, and click the key
                    Hid* hid = hid_keyboard->hid;
                    if(model->last_key_code == HID_KEYBOARD_L_SHIFT) {
                        // Normal, Shift, and AltGr if the layout uses it
                        model->level++;
                        if(model->level > HidKeyboardLevelAltGr ||
                           (model->level == HidKeyboardLevelAltGr && !model->symbols.has_alt_gr)) {
                            model->level = HidKeyboardLevelNormal;
                        }
                        // With a layout loaded, the modifiers are part of each key
                        // press, so they are not held on the host here. In the US
                        // default, Shift stays a held modifier.
                        if(!hid->keyboard_layout_loaded) {
                            hid_keyboard_modifier_set(
                                hid, KEY_MOD_LEFT_SHIFT, model->level == HidKeyboardLevelShift);
                        }
                    } else if(model->last_key_code == HID_KEYBOARD_L_ALT) {
                        model->alt = !model->alt;
                        hid_keyboard_modifier_set(hid, KEY_MOD_LEFT_ALT, model->alt);
                    } else if(model->last_key_code == HID_KEYBOARD_L_CTRL) {
                        model->ctrl = !model->ctrl;
                        hid_keyboard_modifier_set(hid, KEY_MOD_LEFT_CTRL, model->ctrl);
                    } else if(model->last_key_code == HID_KEYBOARD_L_GUI) {
                        model->gui = !model->gui;
                        hid_keyboard_modifier_set(hid, KEY_MOD_LEFT_GUI, model->gui);
                    } else {
                        uint16_t code = model->last_key_code;

                        if(hid->keyboard_layout_loaded) {
                            // Ctrl/Alt/Gui remain held via their toggles
                            if(hid_keyboard_is_character_key(code)) {
                                code = hid_keyboard_symbols_get_code(
                                    &model->symbols, hid->keyboard_layout, code, model->level);
                            } else if(model->level == HidKeyboardLevelShift) {
                                // Space, arrows, Enter and so on
                                code |= KEY_MOD_LEFT_SHIFT;
                            }
                        }

                        model->last_key_code = code;
                        hid_hal_keyboard_press(hid, code);
                    }

                } else if(event->type == InputTypeRelease) {
                    // Release happens after short and long presses
                    hid_hal_keyboard_release(hid_keyboard->hid, model->last_key_code);
                    // Mac layouts have characters with Alt. Releasing one also
                    // releases the Alt that is held by its toggle.
                    if(model->alt && (model->last_key_code & KEY_MOD_LEFT_ALT)) {
                        hid_hal_keyboard_press(hid_keyboard->hid, KEY_MOD_LEFT_ALT);
                    }
                    model->ok_pressed = false;
                }
            } else if(event->key == InputKeyBack) {
                // If back is pressed for a short time, backspace
                if(event->type == InputTypePress) {
                    model->back_pressed = true;
                } else if(event->type == InputTypeShort) {
                    hid_hal_keyboard_press(hid_keyboard->hid, HID_KEYBOARD_DELETE);
                    hid_hal_keyboard_release(hid_keyboard->hid, HID_KEYBOARD_DELETE);
                } else if(event->type == InputTypeRelease) {
                    model->back_pressed = false;
                }
            } else if(event->type == InputTypePress || event->type == InputTypeRepeat) {
                // Cycle the selected keys
                if(event->key == InputKeyUp) {
                    hid_keyboard_get_select_key(model, (HidKeyboardPoint){.x = 0, .y = -1});
                } else if(event->key == InputKeyDown) {
                    hid_keyboard_get_select_key(model, (HidKeyboardPoint){.x = 0, .y = 1});
                } else if(event->key == InputKeyLeft) {
                    hid_keyboard_get_select_key(model, (HidKeyboardPoint){.x = -1, .y = 0});
                } else if(event->key == InputKeyRight) {
                    hid_keyboard_get_select_key(model, (HidKeyboardPoint){.x = 1, .y = 0});
                }
            }
        },
        true);
}

static bool hid_keyboard_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    HidKeyboard* hid_keyboard = context;
    bool consumed = false;

    if(event->type == InputTypeLong && event->key == InputKeyBack) {
        hid_hal_keyboard_release_all(hid_keyboard->hid);
        with_view_model(
            hid_keyboard->view,
            HidKeyboardModel * model,
            {
                model->level = HidKeyboardLevelNormal;
                model->alt = false;
                model->ctrl = false;
                model->gui = false;
            },
            true);
    } else {
        hid_keyboard_process(hid_keyboard, event);
        consumed = true;
    }

    return consumed;
}

HidKeyboard* hid_keyboard_alloc(Hid* bt_hid) {
    HidKeyboard* hid_keyboard = malloc(sizeof(HidKeyboard));
    hid_keyboard->view = view_alloc();
    hid_keyboard->hid = bt_hid;
    view_set_context(hid_keyboard->view, hid_keyboard);
    view_allocate_model(hid_keyboard->view, ViewModelTypeLocking, sizeof(HidKeyboardModel));
    view_set_draw_callback(hid_keyboard->view, hid_keyboard_draw_callback);
    view_set_input_callback(hid_keyboard->view, hid_keyboard_input_callback);

    with_view_model(
        hid_keyboard->view,
        HidKeyboardModel * model,
        {
            model->y = 1;
            snprintf(model->layout_badge, sizeof(model->layout_badge), "US");
            hid_keyboard_symbols_load(&model->symbols, NULL, NULL);
        },
        true);

    return hid_keyboard;
}

void hid_keyboard_free(HidKeyboard* hid_keyboard) {
    furi_assert(hid_keyboard);
    view_free(hid_keyboard->view);
    free(hid_keyboard);
}

View* hid_keyboard_get_view(HidKeyboard* hid_keyboard) {
    furi_assert(hid_keyboard);
    return hid_keyboard->view;
}

void hid_keyboard_set_connected_status(HidKeyboard* hid_keyboard, bool connected) {
    furi_assert(hid_keyboard);
    with_view_model(
        hid_keyboard->view, HidKeyboardModel * model, { model->connected = connected; }, true);
}

void hid_keyboard_set_layout(HidKeyboard* hid_keyboard, const char* badge) {
    furi_assert(hid_keyboard);
    // Reset the on-screen modifier state: a loaded layout and the US default
    // drive the Shift modifier differently, so leaving one set across a switch
    // would desync the view from the host. The host-side release of any held
    // keys is the caller's job (hid_layout_select), because this also runs
    // during hid_alloc() before the BLE profile exists.
    const Hid* hid = hid_keyboard->hid;
    with_view_model(
        hid_keyboard->view,
        HidKeyboardModel * model,
        {
            snprintf(model->layout_badge, sizeof(model->layout_badge), "%s", badge);
            hid_keyboard_symbols_load(
                &model->symbols,
                hid->keyboard_layout_loaded ? hid->keyboard_layout : NULL,
                furi_string_get_cstr(hid->keyboard_layout_path));
            model->level = HidKeyboardLevelNormal;
            model->alt = false;
            model->ctrl = false;
            model->gui = false;
        },
        true);
}
