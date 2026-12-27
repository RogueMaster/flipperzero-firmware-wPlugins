#pragma once

#include <gui/canvas.h>
#include <input/input.h>
#include "sweetir.h"

void screen_nav_draw(Canvas* canvas, const SweetIrState* state);
void screen_nav_input(SweetIrState* state, InputKey key, InputType type);
