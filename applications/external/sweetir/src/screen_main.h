#pragma once

#include <gui/canvas.h>
#include <input/input.h>
#include <stdbool.h>
#include "sweetir.h"

/* Returns true if a button on this screen sends the signal. */
bool screen_main_uses_signal(const char* name);
void screen_main_draw(Canvas* canvas, const SweetIrState* state);

/* Returns false if the app should exit. */
bool screen_main_input(SweetIrState* state, InputKey key, InputType type);
