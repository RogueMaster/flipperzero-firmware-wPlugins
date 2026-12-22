#include "scroll_text.h"
#include "protocol.h"
#include <string.h>

void fw_scroll_text_draw(Canvas* canvas, int32_t x, int32_t y, size_t width, const char* text,
                         size_t capacity, uint32_t scroll) {
    char line[FW_FILENAME_MAX + 4]; /* Longest row, ellipsis, terminator. */
    size_t length = 0;
    while(length < capacity && length < FW_FILENAME_MAX && text[length])
        ++length;
    memcpy(line, text, length);
    line[length] = 0;
    if(!width)
        return;
    if(canvas_string_width(canvas, line) > width) {
        /* Pause at the start is supplied by the menu's text_scroll clock.
         * Three blank positions separate the tail from the next cycle. */
        size_t offset = scroll % (length + 3);
        if(offset > length)
            offset = length;
        length -= offset;
        memmove(line, line + offset, length);
        memcpy(line + length, "...", 4);
        while(length && canvas_string_width(canvas, line) > width) {
            --length;
            memcpy(line + length, "...", 4);
        }
        /* Also handle narrower-than-ellipsis columns without drawing outside. */
        length = strlen(line);
        while(length && canvas_string_width(canvas, line) > width)
            line[--length] = 0;
    }
    canvas_draw_str(canvas, x, y, line);
}
