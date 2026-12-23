#include "scrollbar.h"

ScrollbarThumb scrollbar_thumb(
    size_t first_shown_row,
    size_t row_count,
    size_t shown_row_count,
    size_t track_length) {
    ScrollbarThumb thumb = {0};

    if(row_count <= shown_row_count) {
        return thumb;
    }

    /* Rounded down, then raised to a pixel: at many rows the share would draw none. */
    thumb.length = track_length * shown_row_count / row_count;

    if(thumb.length == 0) {
        thumb.length = 1;
    }

    thumb.offset = (track_length - thumb.length) * first_shown_row / (row_count - shown_row_count);

    return thumb;
}
