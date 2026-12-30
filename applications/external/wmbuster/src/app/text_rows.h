#pragma once
/* Helpers on decoded text: a title line, then "Label  Value" rows. */

#include <stddef.h>

/* The reading the export names: the value of the first row after the title,
 * passing over flags and version strings, which are no reading. Empty when
 * there are only those. */
void wmbus_text_summary(const char* text, char* out, size_t cap);
