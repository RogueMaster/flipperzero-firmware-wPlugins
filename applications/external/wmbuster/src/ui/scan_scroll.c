/* Scrolling of the Scan list: see scan_scroll.h. */

#include "scan_scroll.h"

size_t scan_scroll_fit(size_t scroll, size_t cursor, size_t rows, size_t visible) {
    if(scroll > cursor) scroll = cursor;
    if(cursor >= scroll + visible) scroll = cursor - visible + 1;
    /* A filter may have shortened the list above the old window. */
    const size_t last = rows > visible ? rows - visible : 0;
    return scroll < last ? scroll : last;
}
