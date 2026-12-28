#pragma once
/* Which rows of the Scan list are on screen. No furi includes, so it builds
 * in the host tests. */

#include <stddef.h>

/* The topmost visible row, moved from `scroll` only as far as needed: the
 * cursor is on screen, and no line stays empty while there are rows above.
 * `cursor` is below `rows`, or 0 in an empty list. */
size_t scan_scroll_fit(size_t scroll, size_t cursor, size_t rows, size_t visible);
