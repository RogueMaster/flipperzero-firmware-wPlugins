#include "view_status_row.h"

#include "view_fit.h"
#include "view_point.h"
#include "view_segment.h"

static const struct {
    ViewSegment rule;
    ViewPoint mark;
    int32_t baseline;
    int32_t gap;
    /* Short of the legend at x 74: the firmware's cut runs up to 2 px past its width. */
    size_t width;
    /* Short of the battery, which follows the press as the legend ends (keymap.c). */
    size_t wide_width;
} view_status_row = {
    .rule = {.start = {.x = 0, .y = 12}, .end = {.x = 127, .y = 12}},
    .mark = {.x = 2, .y = 1},
    .baseline = 9,
    .gap = 3,
    .width = 60,
    .wide_width = 85,
};

static void
    view_status_row_draw_fit(Canvas* canvas, const Icon* mark, size_t width, const char* text) {
    view_point_draw_icon(canvas, &view_status_row.mark, mark);
    canvas_set_font(canvas, FontPrimary);
    view_fit_draw_str(
        canvas,
        view_status_row.mark.x + icon_get_width(mark) + view_status_row.gap,
        view_status_row.baseline,
        width,
        text);
    view_segment_draw(canvas, &view_status_row.rule);
}

void view_status_row_draw(Canvas* canvas, const Icon* mark, const char* text) {
    view_status_row_draw_fit(canvas, mark, view_status_row.width, text);
}

void view_status_row_draw_wide(Canvas* canvas, const Icon* mark, const char* text) {
    view_status_row_draw_fit(canvas, mark, view_status_row.wide_width, text);
}
