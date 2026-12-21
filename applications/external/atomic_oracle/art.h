/*
 * Atomic Oracle line art: radiation trefoil and polyhedral dice.
 * Only uses the GUI canvas API, so it can be previewed on the host.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <gui/canvas.h>
#include <stdint.h>

/* Radiation trefoil centred at (cx, cy), radius r, rotated by rot_deg. */
void art_trefoil(Canvas* canvas, int32_t cx, int32_t cy, int32_t r, float rot_deg);

/*
 * Wireframe die with the given number of sides (2, 4, 6, 8, 10, 12, 20, 100)
 * centred at (cx, cy) with radius r, rotated by rot_deg. The D6 shows pips;
 * the other dice carry no numbers so they never compete with the result.
 */
void art_die(Canvas* canvas, uint8_t sides, int32_t cx, int32_t cy, int32_t r, float rot_deg);
