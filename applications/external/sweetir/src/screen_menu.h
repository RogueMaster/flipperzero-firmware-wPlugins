#pragma once

#include <gui/canvas.h>
#include <input/input.h>
#include "sweetir.h"

void screen_menu_draw(Canvas* canvas, const SweetIrState* state);
void screen_menu_input(SweetIrState* state, InputKey key, InputType type);
