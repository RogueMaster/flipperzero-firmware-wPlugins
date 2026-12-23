#include "view_options.h"

#include <f0_claude_remote_icons.h>

#include "../core/option_toggle.h"
#include "../core/scrollbar.h"
#include "view_fit.h"
#include "view_layout_name.h"
#include "view_plate.h"
#include "view_point.h"
#include "view_rectangle.h"
#include "view_unassigned.h"

typedef void (*ViewOptionsValueDraw)(
    Canvas* canvas,
    const ViewPoint* origin,
    const char* const* words,
    size_t value);

typedef struct {
    const char* name;
    const char* const* words;
    ViewOptionsValueDraw draw_value;
} ViewOptionsRow;

typedef struct {
    void (*draw)(Canvas* canvas, const ViewPoint* origin, const ViewState* state, Option option);
    ViewPoint left_arrow;
} ViewOptionsKind;

static const struct {
    ViewPlate plate;
    ViewPoint hold_mark;
    ViewPoint hold_text;
    ViewPoint tap_text;
    size_t hold_width;
} view_options_legend = {
    .plate = {.x = 63, .y = 0, .width = 64},
    .hold_mark = {.x = 66, .y = 2},
    .hold_text = {.x = 77, .y = 9},
    .tap_text = {.x = 101, .y = 9},
    .hold_width = 36,
};

/* A row's items, each from its row's origin. */
static const struct {
    ViewRectangle preview;
    ViewRectangle cursor;
    ViewPoint name;
    /* The text sits 1 px above the outline's middle, where the g of Backlight clears its bottom. */
    ViewPoint word;
    ViewPoint layout_name;
    ViewPoint right_arrow;
} view_options_row_items = {
    .preview = {.x = 90, .y = 2, .width = 25, .height = 9},
    .cursor = {.x = 1, .y = 0, .width = 125, .height = 13},
    .name = {.x = 5, .y = 9},
    .word = {.x = 102, .y = 9},
    .layout_name = {.x = 81, .y = 9},
    .right_arrow = {.x = 120, .y = 2},
};

static const int32_t view_options_row_height = 15;

static const struct {
    /* Clear of the cursor's outline, which ends at x 125, from the first row's top to the last
     * row's bottom: the rows start at its top. */
    ViewRectangle area;
    int32_t dot_spacing;
} view_options_track = {
    .area = {.x = 127, .y = 16, .width = 1, .height = 43},
    .dot_spacing = 2,
};

static const char* const view_options_vibration_words[OptionToggleMAX] = {
    [OptionToggleOff] = "Off",
    [OptionToggleOn] = "On",
};

static const char* const view_options_backlight_words[OptionToggleMAX] = {
    [OptionToggleOff] = "Auto",
    [OptionToggleOn] = "On",
};

static void view_options_draw_word(
    Canvas* canvas,
    const ViewPoint* origin,
    const char* const* words,
    size_t value) {
    ViewPoint word = view_point_moved(&view_options_row_items.word, *origin);
    view_point_draw_str_centered(canvas, &word, words[value]);
}

/* The main screen's own drawing, at true size. */
static void view_options_draw_preview(
    Canvas* canvas,
    const ViewPoint* origin,
    const char* const* words,
    size_t value) {
    UNUSED(words);

    ViewRectangle outline = view_rectangle_moved(&view_options_row_items.preview, *origin);
    view_rectangle_draw_outline(canvas, &outline);

    ViewRectangle inside = view_rectangle_inside(&outline);
    ViewUnassignedHalf half = view_unassigned_half(&inside);
    view_unassigned_draw(canvas, &half, (UnassignedLook)value);
}

static const ViewOptionsRow view_options_rows[OptionMAX] = {
    [OptionVibration] =
        {.name = "Vibration",
         .words = view_options_vibration_words,
         .draw_value = view_options_draw_word},
    [OptionBacklight] =
        {.name = "Backlight",
         .words = view_options_backlight_words,
         .draw_value = view_options_draw_word},
    [OptionUnassigned] = {.name = "Unassigned", .draw_value = view_options_draw_preview},
};

static void view_options_draw_plate(Canvas* canvas) {
    ViewPlate hold =
        view_plate_narrowed(&view_options_legend.plate, view_options_legend.hold_width);

    view_plate_draw_cleared_outline(canvas, &view_options_legend.plate);
    view_plate_draw_fill(canvas, &hold);
    view_plate_draw_white_icon(canvas, &view_options_legend.hold_mark, &I_back);
    view_plate_draw_white_str(canvas, &view_options_legend.hold_text, "EXIT");
    view_point_draw_str(canvas, &view_options_legend.tap_text, "BACK");
}

static void view_options_draw_option(
    Canvas* canvas,
    const ViewPoint* origin,
    const ViewState* state,
    Option option) {
    const ViewOptionsRow* row = &view_options_rows[option];
    ViewPoint name = view_point_moved(&view_options_row_items.name, *origin);
    view_point_draw_str(canvas, &name, row->name);
    row->draw_value(canvas, origin, row->words, state->options[option]);
}

static void view_options_draw_layout(
    Canvas* canvas,
    const ViewPoint* origin,
    const ViewState* state,
    Option option) {
    UNUSED(option);

    FuriString* fit = furi_string_alloc();
    view_fit_str(canvas, view_layout_name_width, state->layout->name, fit);

    ViewPoint name = view_point_moved(&view_options_row_items.name, *origin);
    view_point_draw_str(canvas, &name, "Layout");

    ViewPoint layout_name = view_point_moved(&view_options_row_items.layout_name, *origin);
    view_point_draw_str_centered(canvas, &layout_name, furi_string_get_cstr(fit));
    furi_string_free(fit);
}

static const ViewOptionsKind view_options_kinds[OptionListRowKindMAX] = {
    [OptionListRowKindOption] = {.draw = view_options_draw_option, .left_arrow = {.x = 80, .y = 2}},
    [OptionListRowKindLayout] = {.draw = view_options_draw_layout, .left_arrow = {.x = 38, .y = 2}},
};

static void
    view_options_draw_cursor(Canvas* canvas, const ViewPoint* origin, const ViewOptionsKind* kind) {
    ViewRectangle cursor = view_rectangle_moved(&view_options_row_items.cursor, *origin);
    view_rectangle_draw_outline(canvas, &cursor);

    ViewPoint left_arrow = view_point_moved(&kind->left_arrow, *origin);
    view_point_draw_icon(canvas, &left_arrow, &I_left);

    ViewPoint right_arrow = view_point_moved(&view_options_row_items.right_arrow, *origin);
    view_point_draw_icon(canvas, &right_arrow, &I_right);
}

static void view_options_draw_scrollbar(Canvas* canvas, ScrollbarThumb thumb) {
    if(thumb.length == 0) {
        return;
    }

    int32_t last_row = view_rectangle_last_row(&view_options_track.area);

    for(int32_t y = view_options_track.area.y; y <= last_row;
        y += view_options_track.dot_spacing) {
        canvas_draw_dot(canvas, view_options_track.area.x, y);
    }

    ViewRectangle box = view_rectangle_rows(&view_options_track.area, thumb.offset, thumb.length);
    view_rectangle_draw_box(canvas, &box);
}

void view_options_draw(Canvas* canvas, const ViewState* state) {
    const OptionList* option_list = state->option_list;
    size_t shown_end = state->first_shown_row + option_list->shown_row_count;
    ViewPoint origin = {.x = 0, .y = view_options_track.area.y};

    canvas_set_font(canvas, FontSecondary);
    view_options_draw_plate(canvas);

    for(size_t row = state->first_shown_row; row < option_list->row_count && row < shown_end;
        row++) {
        const ViewOptionsKind* kind = &view_options_kinds[option_list->rows[row].kind];
        kind->draw(canvas, &origin, state, option_list->rows[row].option);

        if(row == state->cursor) {
            view_options_draw_cursor(canvas, &origin, kind);
        }

        origin.y += view_options_row_height;
    }

    view_options_draw_scrollbar(
        canvas,
        scrollbar_thumb(
            state->first_shown_row,
            option_list->row_count,
            option_list->shown_row_count,
            view_options_track.area.height));
}
