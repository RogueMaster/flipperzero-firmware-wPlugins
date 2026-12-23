#pragma once

#include <stddef.h>

/* A length of 0 is no thumb: the list fits. */
typedef struct {
    size_t offset;
    size_t length;
} ScrollbarThumb;

ScrollbarThumb scrollbar_thumb(
    size_t first_shown_row,
    size_t row_count,
    size_t shown_row_count,
    size_t track_length);
