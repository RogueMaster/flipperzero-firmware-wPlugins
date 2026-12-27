#include "view_label.h"

#include "view_fit.h"
#include "view_line.h"
#include "view_mark.h"

static const size_t view_label_mark_gap = 1;

static size_t view_label_mark_advance(const Icon* mark) {
    if(mark == NULL) {
        return 0;
    }

    return icon_get_width(mark) + view_label_mark_gap;
}

static size_t view_label_span(Canvas* canvas, const Icon* mark, const FuriString* text) {
    if(!furi_string_empty(text)) {
        return view_label_mark_advance(mark) +
               canvas_string_width(canvas, furi_string_get_cstr(text));
    }

    if(mark == NULL) {
        return 0;
    }

    return icon_get_width(mark);
}

size_t view_label_width(Canvas* canvas, const LayoutLabel* label, size_t most) {
    const Icon* mark = view_mark_icon(label->mark);
    FuriString* text = furi_string_alloc();

    if(label->text != NULL) {
        furi_string_set_strn(text, label->text, most);
    }

    size_t width = view_label_span(canvas, mark, text);

    furi_string_free(text);

    return width;
}

void view_label_cut(Canvas* canvas, const LayoutLabel* label, size_t room, ViewLabel* cut) {
    cut->mark = view_mark_icon(label->mark);
    furi_string_reset(cut->text);

    size_t taken = view_label_mark_advance(cut->mark);

    if(label->text != NULL && taken < room) {
        view_fit_str(canvas, room - taken, label->text, cut->text);
    }

    /* A mark says more than an ellipsis alone. */
    if(cut->mark != NULL && furi_string_equal_str(cut->text, "...")) {
        furi_string_reset(cut->text);
    }

    cut->width = view_label_span(canvas, cut->mark, cut->text);
}

void view_label_draw(Canvas* canvas, int32_t x, int32_t top, const ViewLabel* cut, Color color) {
    canvas_set_color(canvas, color);

    if(cut->mark != NULL) {
        view_line_draw_mark(canvas, x, top, cut->mark);
    }

    if(!furi_string_empty(cut->text)) {
        view_line_draw_str(
            canvas,
            x + (int32_t)view_label_mark_advance(cut->mark),
            top,
            furi_string_get_cstr(cut->text));
    }

    canvas_set_color(canvas, ColorBlack);
}
