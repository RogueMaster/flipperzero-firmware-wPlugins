#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Returns false on invalid UTF-8, a code point above U+00FF, or when out_cap is too small.
 * out is always NUL-terminated when out_cap > 0. */
bool dwi_utf8_to_latin1(const char* in, char* out, size_t out_cap);

size_t dwi_latin1_len(const char* s);

/* canvas_draw_str decodes UTF-8, so Latin-1 text is converted back right before drawing.
 * Returns false when out_cap is too small; out is always NUL-terminated when out_cap > 0. */
bool dwi_latin1_to_utf8(const char* in, char* out, size_t out_cap);

/* Upper-cases a Latin-1 letter; characters without a Latin-1 upper case (ß, ÿ) are unchanged. */
char dwi_latin1_upper(char c);
