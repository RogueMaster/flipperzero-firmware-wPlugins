#pragma once

#include <gui/canvas.h>
#include "../lrf_model.h"

/* Drawing only: no hardware I/O, timing, input handling or state mutation. */
void lrf_ui_draw(Canvas* canvas, void* model);
void lrf_ui_draw_menu(Canvas* canvas, void* model);
void lrf_ui_draw_settings(Canvas* canvas, void* model);
