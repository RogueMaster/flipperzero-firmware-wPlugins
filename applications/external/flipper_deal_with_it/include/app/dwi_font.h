#pragma once

#include <stdint.h>

#define DWI_GLYPH_W      6
#define DWI_GLYPH_H      10
/* Rows above the baseline that the glyph cell covers. */
#define DWI_GLYPH_ASCENT 8

extern const uint8_t dwi_font_6x10[2000];
