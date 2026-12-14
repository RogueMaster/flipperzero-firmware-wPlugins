#include "irs_draw.h"

#include <string.h>

#define LINE_MAX_CHARS 40

void irs_draw_lines(Canvas* canvas, int32_t x, int32_t y, uint8_t line_height, const char* text) {
    char line[LINE_MAX_CHARS + 1];
    while(*text) {
        const size_t length = strcspn(text, "\n");
        const size_t copied = length < LINE_MAX_CHARS ? length : LINE_MAX_CHARS;
        memcpy(line, text, copied);
        line[copied] = '\0';
        canvas_draw_str(canvas, x, y, line);
        y += line_height;
        text += length;
        if(*text == '\n') text++;
    }
}

void irs_draw_fitting(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint8_t max_width,
    const char* long_text,
    const char* short_text) {
    const bool fits = canvas_string_width(canvas, long_text) <= max_width;
    canvas_draw_str(canvas, x, y, fits ? long_text : short_text);
}
