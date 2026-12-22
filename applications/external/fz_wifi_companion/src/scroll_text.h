#pragma once
#include <gui/canvas.h>

/* Read at most capacity bytes from the row, including when it has no terminator. */
void fw_scroll_text_draw(
    Canvas*,
    int32_t x,
    int32_t y,
    size_t width,
    const char* text,
    size_t capacity,
    uint32_t scroll);
