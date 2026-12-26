#pragma once

#include <stddef.h>
#include <stdint.h>

#define BIG_GLYPH_HEIGHT 21
#define WORDMARK_WIDTH   110
#define WORDMARK_HEIGHT  14

extern const uint8_t wordmark_bits[];

/* Bitmap (XBM) of a large tile letter, NULL if no element symbol uses it. */
const uint8_t* big_glyph(char ch, uint8_t* width);
