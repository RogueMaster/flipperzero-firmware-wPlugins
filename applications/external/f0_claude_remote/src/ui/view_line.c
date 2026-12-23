#include "view_line.h"

static const int32_t view_line_rows = 7;

/* A shorter picture sits on the line's rows with its spare row above. */
void view_line_draw_mark(Canvas* canvas, int32_t x, int32_t top, const Icon* mark) {
    uint16_t height = icon_get_height(mark);
    int32_t drop = height < view_line_rows ? (view_line_rows - height + 1) / 2 : 0;
    canvas_draw_icon(canvas, x, top + drop, mark);
}

void view_line_draw_str(Canvas* canvas, int32_t x, int32_t top, const char* str) {
    canvas_draw_str(canvas, x, top + view_line_rows, str);
}
