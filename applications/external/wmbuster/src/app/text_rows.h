#pragma once
/* Helpers on decoded text: a title line, then "Label  Value" rows. */

#include <stddef.h>

/* Length of what wmbus_text_copy keeps of `src` in `cap` bytes, NUL not
 * counted. */
size_t wmbus_text_fit(const char* src, size_t cap);

/* Copy decoded text, dropping rows that do not fit whole: a number cut in
 * the middle reads as another number. */
void wmbus_text_copy(char* dst, size_t cap, const char* src);

/* The value the meter list shows: that of the first row after the title,
 * passing over flags and version strings, which are no reading. Empty when
 * there are only those. */
void wmbus_text_summary(const char* text, char* out, size_t cap);
