/* The start-up animation: a magnifying glass slides over a small M and enlarges it. */
#pragma once

#include <stdint.h>

#define SPLASH_WIDTH  128
#define SPLASH_HEIGHT 64
#define SPLASH_BYTES  (SPLASH_WIDTH / 8 * SPLASH_HEIGHT)
#define SPLASH_MS     2200

/* Draw the picture for this moment (0 to SPLASH_MS) as an XBM bitmap. */
void splash_render(uint8_t* xbm, uint32_t ms);
