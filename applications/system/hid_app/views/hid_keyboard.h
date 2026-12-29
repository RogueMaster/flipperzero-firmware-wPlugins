#pragma once

#include <gui/view.h>

typedef struct Hid Hid;
typedef struct HidKeyboard HidKeyboard;

HidKeyboard* hid_keyboard_alloc(Hid* bt_hid);

void hid_keyboard_free(HidKeyboard* hid_keyboard);

View* hid_keyboard_get_view(HidKeyboard* hid_keyboard);

void hid_keyboard_set_connected_status(HidKeyboard* hid_keyboard, bool connected);

// Show the layout loaded in Hid on the keys, with its short badge (e.g. "US",
// "DE"). Also resets any sticky modifiers, because modifier handling differs
// between the US default and a loaded layout.
void hid_keyboard_set_layout(HidKeyboard* hid_keyboard, const char* badge);
