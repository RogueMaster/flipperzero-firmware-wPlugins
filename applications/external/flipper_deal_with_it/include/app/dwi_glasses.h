#pragma once

#include <gui/canvas.h>

#define DWI_GLASSES_W       26
#define DWI_GLASSES_H       5
#define DWI_GLASSES_SCALE   2
#define DWI_GLASSES_DRAWN_W (DWI_GLASSES_W * DWI_GLASSES_SCALE)

/* Draws the glasses at twice their size with the top-left corner at (x, y). Rows above the screen
 * are skipped. */
void dwi_glasses_draw(Canvas* canvas, int32_t x, int32_t y);
