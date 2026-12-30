#pragma once
/* How a label/value row of the detail screen is laid out. No furi includes, so
 * it builds in the host tests. */

#include "detail_row.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    RowNote, /* no label: the value over the full width */
    RowBold, /* bold label, value on the same line */
    RowThin, /* the same with the label in the value's font */
    RowSplit, /* bold label alone, the value on the line below */
} RowStyle;

/* Width in px of `s` in the bold label font or in the thin one of the values. */
typedef int (*RowWidth)(void* ctx, bool bold, const char* s);

/* Clear space between a label and its value, px. */
#define ROW_GAP 4

/* The row as the screen words it: "DateTime" is "Time", its marks kept, and a
 * date with a time has no seconds. */
DetailRow row_shown(const DetailRow* row);

/* The first style in which `shown` (from row_shown) fits into `width` px. */
RowStyle row_style(const DetailRow* shown, int width, RowWidth measure, void* ctx);

/* The lines that the rows take in `width` px. */
size_t row_lines(const DetailRow* rows, size_t n, int width, RowWidth measure, void* ctx);
