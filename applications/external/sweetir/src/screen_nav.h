#pragma once

#include <gui/canvas.h>
#include <input/input.h>
#include <stdbool.h>
#include "sweetir.h"

/* Returns true if a button on this screen sends the signal. */
bool screen_nav_uses_signal(const char* name);
void screen_nav_draw(Canvas* canvas, const SweetIrState* state);
void screen_nav_input(SweetIrState* state, InputKey key, InputType type);
