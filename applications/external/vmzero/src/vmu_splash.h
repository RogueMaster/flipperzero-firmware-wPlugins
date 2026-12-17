#pragma once

#include <gui/gui.h>

/* Draw the launch splash, revealing the spiral from the centre outwards.
 * `step` is how much of the polyline to show, 0 (blank) to `steps` (all). */
void vmu_splash_draw(Canvas* canvas, uint32_t step, uint32_t steps);
