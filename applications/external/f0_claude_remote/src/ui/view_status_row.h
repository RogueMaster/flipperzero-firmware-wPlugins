#pragma once

#include <gui/canvas.h>

void view_status_row_draw(Canvas* canvas, const Icon* mark, const char* text);

/* Cut short of the battery instead, for a row the legend has left. */
void view_status_row_draw_wide(Canvas* canvas, const Icon* mark, const char* text);
