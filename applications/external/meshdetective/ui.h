/* The five screens and their keys. */
#pragma once

#include "app.h"

#include <gui/gui.h>

/* Rows of text that fit below the title bar. */
#define UI_ROWS 5

/* View port draw callback; context is the App. Takes the mutex. */
void ui_draw(Canvas* canvas, void* context);

typedef enum {
    UiNone,
    UiAddChannel, /* open the keyboard */
    UiRemoveChannel, /* remove the channel shown in app->channel_row */
} UiAction;

/* Page change, scrolling and switches. Returns what the receive loop has to do.
 * Call with the mutex held. */
UiAction ui_handle_key(App* app, InputKey key, bool held);
