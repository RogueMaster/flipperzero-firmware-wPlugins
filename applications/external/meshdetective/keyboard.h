/* The on-screen keyboard for a new channel name. The radio keeps running behind it. */
#pragma once

#include "app.h"

#include <gui/gui.h>

typedef struct Keyboard Keyboard;

Keyboard* keyboard_alloc(const App* app, Gui* gui);
void keyboard_free(Keyboard* keyboard);
void keyboard_open(Keyboard* keyboard);
/* True once the user has saved or cancelled; then call keyboard_close. */
bool keyboard_finished(const Keyboard* keyboard);
/* Returns the typed name, or NULL when cancelled. Do not call this or keyboard_open with the
 * app's mutex held: they wait for the GUI thread, which takes it to draw. */
const char* keyboard_close(Keyboard* keyboard);
