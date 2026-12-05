#pragma once

#include <gui/view.h>

#include <stddef.h>

/**
 * On-screen keyboard for composing chat messages.
 *
 * Unlike the stock TextInput it has a real Shift key (tap: next letter
 * upper case, tap again: caps lock), a Space bar and a page of digits and
 * symbols. Holding OK on a letter types it in the opposite case.
 */
typedef struct KeyboardView KeyboardView;

typedef void (*KeyboardViewCallback)(void* context);

KeyboardView* keyboard_view_alloc(void);
void keyboard_view_free(KeyboardView* keyboard);
View* keyboard_view_get_view(KeyboardView* keyboard);

/**
 * Start editing buffer (its current contents are kept; pass an empty string
 * for a blank message). callback is called when Send is pressed with at least
 * one character entered. header is copied.
 */
void keyboard_view_setup(
    KeyboardView* keyboard,
    const char* header,
    char* buffer,
    size_t buffer_size,
    KeyboardViewCallback callback,
    void* context);
