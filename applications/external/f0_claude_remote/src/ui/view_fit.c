#include "view_fit.h"

#include <gui/elements.h>

/* elements_string_fit_width measures the whole string once for each byte it drops, so it gets
 * one byte more than the width has pixels, a count no font's glyphs fit in; below the width of
 * its `...` its subtraction wraps, so a string too wide there is cut to nothing. */
void view_fit_str(Canvas* canvas, size_t width, const char* str, FuriString* fit) {
    furi_string_set_strn(fit, str, width + 1);

    if(width < canvas_string_width(canvas, "...") &&
       canvas_string_width(canvas, furi_string_get_cstr(fit)) > width) {
        furi_string_reset(fit);

        return;
    }

    elements_string_fit_width(canvas, fit, width);
}

void view_fit_draw_str(Canvas* canvas, int32_t x, int32_t y, size_t width, const char* str) {
    FuriString* fit = furi_string_alloc();
    view_fit_str(canvas, width, str, fit);
    canvas_draw_str(canvas, x, y, furi_string_get_cstr(fit));
    furi_string_free(fit);
}
