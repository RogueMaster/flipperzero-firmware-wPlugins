#pragma once

#include <stdbool.h>
#include <stdint.h>

/* True when the pixel is already settled at this progress. Monotonic in piece_permille, so the
 * reveal needs no buffer. */
bool dwi_reveal_fixed(uint16_t pixel, uint16_t piece_permille, uint32_t seed);

/* Flickering static for a pixel that is not settled yet: lit for about a quarter of the
 * (pixel, frame) pairs. */
bool dwi_reveal_noise(uint16_t pixel, uint32_t frame, uint32_t seed);
