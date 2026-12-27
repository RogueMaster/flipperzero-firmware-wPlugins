// SPDX-License-Identifier: GPL-3.0-only
// A keyboard under the app's header (the logo and a title), in the firmware keyboard's
// layout: letters and digits, delete, save, and an underscore for a space. OK types a key,
// a held OK a capital; Back leaves (the view's previous callback). It stands in for the
// firmware's TextInput, which has no room for the logo, and is used the same way.
#pragma once

#include <furi.h>
#include <gui/view.h>

typedef struct MtKeyboard MtKeyboard;

// Save was pressed: the text is in the buffer given to mt_keyboard_set_result_callback.
typedef void (*MtKeyboardCallback)(void* context);

MtKeyboard* mt_keyboard_alloc(void);
void mt_keyboard_free(MtKeyboard* keyboard);
View* mt_keyboard_get_view(MtKeyboard* keyboard);

void mt_keyboard_set_header(MtKeyboard* keyboard, const char* title);
// Where the text goes (a NUL-terminated string of at most size - 1 bytes), and what Save
// calls. With clear_default, what the buffer holds goes at the first key.
void mt_keyboard_set_result_callback(
    MtKeyboard* keyboard,
    MtKeyboardCallback callback,
    void* context,
    char* buffer,
    size_t size,
    bool clear_default);
