#include "hid_reveal.h"
#include <gui/elements.h>
#include "../hid.h"

#include "hid_icons.h"

#define TAG "HidReveal"

struct HidReveal {
    View* view;
    Hid* hid;
};

typedef struct {
    bool left_pressed;
    bool up_pressed;
    bool right_pressed;
    bool down_pressed;
    bool ok_pressed;
    bool back_pressed;
    bool connected;
} HidRevealModel;

static void hid_reveal_draw_arrow(Canvas* canvas, uint8_t x, uint8_t y, CanvasDirection dir) {
    canvas_draw_triangle(canvas, x, y, 5, 3, dir);
    if(dir == CanvasDirectionBottomToTop) {
        canvas_draw_line(canvas, x, y + 6, x, y - 1);
    } else if(dir == CanvasDirectionTopToBottom) {
        canvas_draw_line(canvas, x, y - 6, x, y + 1);
    } else if(dir == CanvasDirectionRightToLeft) {
        canvas_draw_line(canvas, x + 6, y, x - 1, y);
    } else if(dir == CanvasDirectionLeftToRight) {
        canvas_draw_line(canvas, x - 6, y, x + 1, y);
    }
}

static void hid_reveal_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    HidRevealModel* model = context;

    // Header
#ifdef HID_TRANSPORT_BLE
    if(model->connected) {
        canvas_draw_icon(canvas, 0, 0, &I_Ble_connected_15x15);
    } else {
        canvas_draw_icon(canvas, 0, 0, &I_Ble_disconnected_15x15);
    }
    canvas_set_font(canvas, FontPrimary);
    elements_multiline_text_aligned(canvas, 20, 3, AlignLeft, AlignTop, "Reveal");
#else
    canvas_set_font(canvas, FontPrimary);
    elements_multiline_text_aligned(canvas, 12, 3, AlignLeft, AlignTop, "Reveal");
#endif

    canvas_set_font(canvas, FontSecondary);
    elements_multiline_text_aligned(canvas, 2, 19, AlignLeft, AlignTop, "hold for 2nd fn");

    const uint8_t x_2 = 23;
    const uint8_t x_1 = 2;
    const uint8_t x_3 = 44;

    const uint8_t y_1 = 44;
    const uint8_t y_2 = 65;

    // Up
    canvas_draw_icon(canvas, x_2, y_1, &I_Button_18x18);
    if(model->up_pressed) {
        elements_slightly_rounded_box(canvas, x_2 + 3, y_1 + 2, 13, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    hid_reveal_draw_arrow(canvas, x_2 + 6, y_1 + 6, CanvasDirectionBottomToTop);
    // Hold hint: F
    canvas_draw_str(canvas, x_2 + 11, y_1 + 15, "F");
    canvas_set_color(canvas, ColorBlack);

    // Down
    canvas_draw_icon(canvas, x_2, y_2, &I_Button_18x18);
    if(model->down_pressed) {
        elements_slightly_rounded_box(canvas, x_2 + 3, y_2 + 2, 13, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    hid_reveal_draw_arrow(canvas, x_2 + 6, y_2 + 10, CanvasDirectionTopToBottom);
    canvas_draw_str(canvas, x_2 + 12, y_2 + 13, ".");
    canvas_set_color(canvas, ColorBlack);

    // Left
    canvas_draw_icon(canvas, x_1, y_2, &I_Button_18x18);
    if(model->left_pressed) {
        elements_slightly_rounded_box(canvas, x_1 + 3, y_2 + 2, 13, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    hid_reveal_draw_arrow(canvas, x_1 + 7, y_2 + 4, CanvasDirectionRightToLeft);
    // Hold hint: esc
    canvas_draw_str(canvas, x_1 + 3, y_2 + 15, "esc");
    canvas_set_color(canvas, ColorBlack);

    // Right
    canvas_draw_icon(canvas, x_3, y_2, &I_Button_18x18);
    if(model->right_pressed) {
        elements_slightly_rounded_box(canvas, x_3 + 3, y_2 + 2, 13, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    hid_reveal_draw_arrow(canvas, x_3 + 11, y_2 + 8, CanvasDirectionLeftToRight);
    canvas_set_color(canvas, ColorBlack);

    // Ok
    canvas_draw_icon(canvas, 2, 86, &I_Space_60x18);
    if(model->ok_pressed) {
        elements_slightly_rounded_box(canvas, 5, 88, 55, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_icon(canvas, 11, 90, &I_Ok_btn_9x9);
    elements_multiline_text_aligned(canvas, 26, 98, AlignLeft, AlignBottom, "Space");
    canvas_set_color(canvas, ColorBlack);

    // Back
    canvas_draw_icon(canvas, 2, 107, &I_Space_60x18);
    if(model->back_pressed) {
        elements_slightly_rounded_box(canvas, 5, 109, 55, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_icon(canvas, 5, 111, &I_Pin_back_arrow_10x8);
    elements_multiline_text_aligned(canvas, 20, 119, AlignLeft, AlignBottom, "back|exit");
}

static void hid_reveal_tap(HidReveal* hid_reveal, uint16_t key) {
    hid_hal_keyboard_press(hid_reveal->hid, key);
    hid_hal_keyboard_release(hid_reveal->hid, key);
}

static void hid_reveal_set_pressed(HidReveal* hid_reveal, InputKey key, bool pressed) {
    with_view_model(
        hid_reveal->view,
        HidRevealModel * model,
        {
            if(key == InputKeyUp) {
                model->up_pressed = pressed;
            } else if(key == InputKeyDown) {
                model->down_pressed = pressed;
            } else if(key == InputKeyLeft) {
                model->left_pressed = pressed;
            } else if(key == InputKeyRight) {
                model->right_pressed = pressed;
            } else if(key == InputKeyOk) {
                model->ok_pressed = pressed;
            } else if(key == InputKeyBack) {
                model->back_pressed = pressed;
            }
        },
        true);
}

// Up, Down and Left do something else when held, so their arrow key is sent on
// a short press only. Otherwise holding them would also change the slide.
static void hid_reveal_process_short(HidReveal* hid_reveal, InputKey key) {
    if(key == InputKeyUp) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_UP_ARROW);
    } else if(key == InputKeyDown) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_DOWN_ARROW);
    } else if(key == InputKeyLeft) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_LEFT_ARROW);
    } else if(key == InputKeyBack) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_DELETE);
        hid_hal_consumer_key_press(hid_reveal->hid, HID_CONSUMER_AC_BACK);
        hid_hal_consumer_key_release(hid_reveal->hid, HID_CONSUMER_AC_BACK);
    }
}

static void hid_reveal_process_long(HidReveal* hid_reveal, InputKey key) {
    if(key == InputKeyUp) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_F); // Full screen
    } else if(key == InputKeyDown) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_DOT); // Black screen
    } else if(key == InputKeyLeft) {
        hid_reveal_tap(hid_reveal, HID_KEYBOARD_ESCAPE); // Overview
    }
}

static bool hid_reveal_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    HidReveal* hid_reveal = context;

    if(event->type == InputTypeLong && event->key == InputKeyBack) {
        hid_hal_keyboard_release_all(hid_reveal->hid);
        return false;
    }

    if(event->type == InputTypePress) {
        hid_reveal_set_pressed(hid_reveal, event->key, true);
        if(event->key == InputKeyRight) {
            hid_hal_keyboard_press(hid_reveal->hid, HID_KEYBOARD_RIGHT_ARROW);
        } else if(event->key == InputKeyOk) {
            hid_hal_keyboard_press(hid_reveal->hid, HID_KEYBOARD_SPACEBAR);
        }
    } else if(event->type == InputTypeRelease) {
        hid_reveal_set_pressed(hid_reveal, event->key, false);
        if(event->key == InputKeyRight) {
            hid_hal_keyboard_release(hid_reveal->hid, HID_KEYBOARD_RIGHT_ARROW);
        } else if(event->key == InputKeyOk) {
            hid_hal_keyboard_release(hid_reveal->hid, HID_KEYBOARD_SPACEBAR);
        }
    } else if(event->type == InputTypeShort) {
        hid_reveal_process_short(hid_reveal, event->key);
    } else if(event->type == InputTypeLong) {
        hid_reveal_process_long(hid_reveal, event->key);
    }

    return true;
}

HidReveal* hid_reveal_alloc(Hid* hid) {
    HidReveal* hid_reveal = malloc(sizeof(HidReveal));
    hid_reveal->view = view_alloc();
    hid_reveal->hid = hid;
    view_set_context(hid_reveal->view, hid_reveal);
    view_allocate_model(hid_reveal->view, ViewModelTypeLocking, sizeof(HidRevealModel));
    view_set_draw_callback(hid_reveal->view, hid_reveal_draw_callback);
    view_set_orientation(hid_reveal->view, ViewOrientationVerticalFlip);
    view_set_input_callback(hid_reveal->view, hid_reveal_input_callback);
    return hid_reveal;
}

void hid_reveal_free(HidReveal* hid_reveal) {
    furi_assert(hid_reveal);
    view_free(hid_reveal->view);
    free(hid_reveal);
}

View* hid_reveal_get_view(HidReveal* hid_reveal) {
    furi_assert(hid_reveal);
    return hid_reveal->view;
}

void hid_reveal_set_connected_status(HidReveal* hid_reveal, bool connected) {
    furi_assert(hid_reveal);
    with_view_model(
        hid_reveal->view, HidRevealModel * model, { model->connected = connected; }, true);
}
