#include "draw.h"
#include "../../ink/ink.h"
#include "../tasks/task.h"
#include <stdio.h>
#include <time_tracker_icons.h>

#define DETAILS_WIDTH (INK_W - 8) // leaves room for the scrollbar

// The total of a finished task, right of the beak and above the thumb
static void draw_done(Canvas* canvas, const char* total) {
    const int32_t left = 52;
    const int32_t width = INK_W - left;

    canvas_draw_icon(canvas, -16, INK_BODY_Y, &I_DolphinDone_80x58);
    canvas_set_font(canvas, FontSecondary);
    const int32_t unit_width = canvas_string_width(canvas, "h") + 3;
    canvas_set_font(canvas, FontBigNumbers);
    if(canvas_string_width(canvas, total) + unit_width > width) {
        canvas_set_font(canvas, FontPrimary);
    }
    const int32_t total_width = canvas_string_width(canvas, total);
    const int32_t x = left + (width - total_width - unit_width) / 2;
    canvas_draw_str(canvas, x, 37, total);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x + total_width + 3, 37, "h");
}

void draw_timer(Canvas* canvas, const TimerScreen* timer) {
    char text[24];
    const uint32_t session = timer->session_seconds;
    const uint32_t total = timer->total_minutes * 60 + session;
    const unsigned long hours = total / 3600;
    const unsigned long minutes = total / 60 % 60;

    canvas_clear(canvas);
    ink_header(canvas, timer->name, task_state_label(timer->running, timer->completed));

    // The big number is the task's total. Only a running task has seconds: the
    // file keeps minutes
    if(timer->running) {
        snprintf(
            text, sizeof(text), "%lu:%02lu:%02lu", hours, minutes, (unsigned long)(total % 60));
        ink_reading(canvas, 33, text, NULL);
        snprintf(
            text,
            sizeof(text),
            "%lu:%02lu:%02lu",
            (unsigned long)(session / 3600),
            (unsigned long)(session / 60 % 60),
            (unsigned long)(session % 60));
        ink_fact(canvas, 14, 46, 100, "This session", text);
    } else {
        snprintf(text, sizeof(text), "%lu:%02lu", hours, minutes);
        if(timer->completed) {
            draw_done(canvas, text);
        } else {
            ink_reading(canvas, 37, text, "h");
        }
    }

    ink_keys(canvas, "Back", timer->running ? "Stop" : timer->completed ? NULL : "Start", NULL);
}

void draw_details(
    Canvas* canvas,
    const char* state,
    const DetailsRow* rows,
    uint16_t count,
    uint16_t offset) {
    const InkList list = {.offset = offset};

    canvas_clear(canvas);
    ink_header(canvas, "Details", state);
    for(uint8_t i = 0; i < INK_ROWS && offset + i < count; i++) {
        const DetailsRow* row = &rows[offset + i];
        const int32_t base = INK_BODY_Y + i * INK_ROW_H + 9;
        if(row->label) {
            ink_fact(canvas, 2, base, DETAILS_WIDTH, row->label, row->value);
        } else {
            canvas_set_font(canvas, FontSecondary);
            ink_str_fit(canvas, 2, base, row->value, DETAILS_WIDTH);
        }
    }
    ink_scrollbar(canvas, &list, count, INK_ROWS);
}
