#include "view_notice.h"

#include <f0_claude_remote_icons.h>

#include "view_fit.h"
#include "view_plate.h"
#include "view_point.h"
#include "view_screen.h"

static const struct {
    ViewPlate plate;
    ViewPoint mark;
    ViewPoint text;
    int32_t title_baseline;
    int32_t file_baseline;
    int32_t reason_baseline;
    /* The lines under the message keep 4 px clear of either edge of the screen. */
    size_t width;
} view_notice = {
    .plate = {.x = 38, .y = 50, .width = 52},
    .mark = {.x = 41, .y = 52},
    .text = {.x = 51, .y = 59},
    .title_baseline = 26,
    .file_baseline = 37,
    .reason_baseline = 46,
    .width = 120,
};

static const char* view_notice_reason(LayoutRejectionReason reason) {
    switch(reason) {
    case LayoutRejectionReasonNone:
        break;
    case LayoutRejectionReasonSize:
        return "file is too large";
    case LayoutRejectionReasonType:
        return "not a layout file";
    case LayoutRejectionReasonVersion:
        return "Version missing or unknown";
    case LayoutRejectionReasonName:
        return "Name missing or not ASCII";
    case LayoutRejectionReasonField:
        return "unexpected field";
    case LayoutRejectionReasonRepeat:
        return "button and gesture repeat";
    case LayoutRejectionReasonButton:
        return "unknown button";
    case LayoutRejectionReasonGesture:
        return "gesture missing or unknown";
    case LayoutRejectionReasonAction:
        return "action missing";
    case LayoutRejectionReasonVoice:
        return "voice needs a hold";
    case LayoutRejectionReasonKey:
        return "unknown or reserved key";
    case LayoutRejectionReasonMark:
        return "unknown mark";
    case LayoutRejectionReasonText:
        return "text empty or not ASCII";
    }

    return "";
}

static void view_notice_draw_centered(Canvas* canvas, int32_t y, const char* str) {
    int32_t x = ((int32_t)view_screen()->width - canvas_string_width(canvas, str)) / 2;
    canvas_draw_str(canvas, x, y, str);
}

static void view_notice_draw_file(Canvas* canvas, const LayoutNotice* notice) {
    FuriString* suffix = furi_string_alloc_set_str(":");

    if(notice->rejection.line != 0) {
        furi_string_printf(suffix, ", line %zu:", notice->rejection.line);
    }

    FuriString* line = furi_string_alloc();
    view_fit_str(
        canvas,
        view_notice.width - canvas_string_width(canvas, furi_string_get_cstr(suffix)),
        notice->file,
        line);
    furi_string_cat(line, suffix);
    view_notice_draw_centered(canvas, view_notice.file_baseline, furi_string_get_cstr(line));
    furi_string_free(line);
    furi_string_free(suffix);
}

void view_notice_draw(Canvas* canvas, const LayoutNotice* notice) {
    canvas_set_font(canvas, FontPrimary);
    view_notice_draw_centered(
        canvas,
        view_notice.title_baseline,
        notice->loaded ? "Block not loaded" : "Layout not loaded");
    canvas_set_font(canvas, FontSecondary);
    view_notice_draw_file(canvas, notice);
    view_notice_draw_centered(
        canvas, view_notice.reason_baseline, view_notice_reason(notice->rejection.reason));
    view_plate_draw_outline(canvas, &view_notice.plate);
    view_point_draw_icon(canvas, &view_notice.mark, &I_ok);
    view_point_draw_str(canvas, &view_notice.text, "continue");
}
