/*
 * Layout of a step screen (128x64):
 *   y 0..11   "3/7 Vibration" and a rule; baseline 8 keeps descenders off the rule
 *   y 12..51  two or three text lines, the question in bold
 *   y 52..63  button hints
 * Every fixed text here was measured to fit 126 px in its font.
 */
#include "shqipe_check.h"

#include <gui/elements.h>

#define TITLE_Y    8
#define LINE_1_Y   22
#define LINE_2_Y   32
#define LINE_3_Y   42
#define VERDICT_Y  46
#define CHECKER_PX 4

// Buttons in reading order; InputKey itself is ordered Up, Down, Right, Left
static const InputKey button_boxes[InputKeyMAX] = {
    InputKeyUp,
    InputKeyDown,
    InputKeyLeft,
    InputKeyRight,
    InputKeyOk,
    InputKeyBack,
};

static const char* const colour_names[] = {"red", "green", "blue"};

/* ------------------------------------------------------------ building blocks */

static void draw_centered(Canvas* canvas, int32_t y, const char* text) {
    canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, text);
}

static void draw_bold_centered(Canvas* canvas, int32_t y, const char* text) {
    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, y, text);
    canvas_set_font(canvas, FontSecondary);
}

static void draw_pair(Canvas* canvas, int32_t y, const char* left, const char* right) {
    canvas_draw_str(canvas, 2, y, left);
    canvas_draw_str_aligned(canvas, 125, y, AlignRight, AlignBottom, right);
}

static void draw_title(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, TITLE_Y, title);
    canvas_draw_line(canvas, 0, 11, 127, 11);
    canvas_set_font(canvas, FontSecondary);
}

static void draw_step_title(Canvas* canvas, const CheckState* s) {
    char title[32];
    snprintf(
        title,
        sizeof(title),
        "%u/%u %s",
        s->step + 1u,
        (unsigned)StepCount,
        check_step_names[s->step]);
    draw_title(canvas, title);
}

// Left = problem, OK = works, Right = skip; the labels answer the question asked
static void draw_question(
    Canvas* canvas,
    const char* line_1,
    const char* line_2,
    const char* question,
    const char* problem_label,
    const char* works_label) {
    draw_centered(canvas, LINE_1_Y, line_1);
    draw_centered(canvas, LINE_2_Y, line_2);
    draw_bold_centered(canvas, VERDICT_Y, question);
    elements_button_left(canvas, problem_label);
    elements_button_center(canvas, works_label);
    elements_button_right(canvas, "Skip");
}

static void format_gib(char* text, size_t size, const char* label, uint32_t mib) {
    snprintf(
        text,
        size,
        "%s %lu.%lu GB",
        label,
        (unsigned long)(mib / 1024),
        (unsigned long)((mib % 1024) * 10 / 1024));
}

/* ------------------------------------------------------------ intro and summary */

static void draw_intro(Canvas* canvas, const CheckState* s) {
    draw_bold_centered(canvas, 10, "Device Check");
    if(s->last.valid) {
        char counts[32];
        snprintf(
            counts,
            sizeof(counts),
            "%u OK, %u %s",
            s->last.ok,
            s->last.problems,
            s->last.problems == 1 ? "problem" : "problems");
        draw_centered(canvas, LINE_1_Y, "Last check:");
        draw_centered(canvas, LINE_2_Y, s->last.date);
        draw_centered(canvas, LINE_3_Y, counts);
    } else {
        draw_centered(canvas, LINE_1_Y, "Seven short steps test");
        draw_centered(canvas, LINE_2_Y, "the buttons, screen, sound,");
        draw_centered(canvas, LINE_3_Y, "battery, card and more.");
    }
    elements_button_center(canvas, "Start");
}

static void draw_summary(Canvas* canvas, const CheckState* s) {
    draw_title(canvas, "Summary");
    canvas_draw_str_aligned(
        canvas,
        127,
        TITLE_Y,
        AlignRight,
        AlignBottom,
        s->report_saved ? "Report saved" : "Report not saved");
    for(size_t row = 0; row < SUMMARY_ROWS; row++) {
        size_t step = s->summary_top + row;
        if(step >= StepCount) break;
        int32_t y = 20 + row * 10;
        canvas_draw_str(canvas, 2, y, check_step_names[step]);
        canvas_draw_str_aligned(
            canvas, 121, y, AlignRight, AlignBottom, check_result_name(s->results[step]));
    }
    elements_scrollbar_pos(canvas, 127, 13, 38, s->summary_top, StepCount - SUMMARY_ROWS + 1);
    elements_button_center(canvas, "Done");
}

/* ------------------------------------------------------------ steps */

static void draw_button_box(Canvas* canvas, size_t index, const char* name, bool seen) {
    int32_t x = 2 + (index % 3) * 42;
    int32_t y = 25 + (index / 3) * 14;
    if(seen) {
        canvas_draw_rbox(canvas, x, y, 40, 12, 2);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, y, 40, 12, 2);
    }
    canvas_draw_str_aligned(canvas, x + 20, y + 9, AlignCenter, AlignBottom, name);
    canvas_set_color(canvas, ColorBlack);
}

// Filled boxes were seen, outlined boxes are still missing
static void draw_buttons(Canvas* canvas, const CheckState* s) {
    draw_centered(canvas, 21, "Press each button once");
    for(size_t i = 0; i < InputKeyMAX; i++) {
        InputKey key = button_boxes[i];
        draw_button_box(canvas, i, check_key_names[key], s->keys_seen & (1u << key));
    }
    char hint[40];
    uint32_t idle_seconds = s->phase_ticks / TICKS_PER_SECOND;
    uint32_t timeout_seconds = BUTTONS_TIMEOUT_TICKS / TICKS_PER_SECOND;
    if(s->phase == ButtonsAllSeen) {
        strlcpy(hint, "All six buttons work", sizeof(hint));
    } else if(idle_seconds >= 5 && idle_seconds < timeout_seconds) {
        snprintf(
            hint,
            sizeof(hint),
            "No press: problem in %lu s",
            (unsigned long)(timeout_seconds - idle_seconds));
    } else {
        strlcpy(hint, "Hold Back to stop the check", sizeof(hint));
    }
    draw_centered(canvas, 62, hint);
}

static void draw_checkerboard(Canvas* canvas) {
    for(int32_t y = 0; y < 64; y += CHECKER_PX) {
        for(int32_t x = (y / CHECKER_PX % 2) * CHECKER_PX; x < 128; x += 2 * CHECKER_PX) {
            canvas_draw_box(canvas, x, y, CHECKER_PX, CHECKER_PX);
        }
    }
}

// The three pictures use the whole screen: no title, no hints
static void draw_screen_step(Canvas* canvas, const CheckState* s) {
    switch(s->phase) {
    case ScreenPhaseInfo:
        draw_step_title(canvas, s);
        draw_centered(canvas, LINE_1_Y, "Three pictures follow:");
        draw_centered(canvas, LINE_2_Y, "black, white and squares.");
        draw_centered(canvas, LINE_3_Y, "Press OK after each one.");
        elements_button_center(canvas, "Next");
        elements_button_right(canvas, "Skip");
        break;
    case ScreenPhaseBlack:
        canvas_draw_box(canvas, 0, 0, 128, 64);
        break;
    case ScreenPhaseWhite:
        break;
    case ScreenPhaseChecker:
        draw_checkerboard(canvas);
        break;
    default:
        draw_step_title(canvas, s);
        draw_question(
            canvas,
            "A dead pixel stayed dark",
            "or light in every picture.",
            "Any dead pixels?",
            "Yes",
            "No");
        break;
    }
}

static const char* battery_verdict_text(const BatteryReading* b) {
    if(!b->gauge_ok) return "No battery reading";
    if(check_battery_verdict(b) == ResultOk) return "Battery is fine";
    return b->health < BATTERY_MIN_HEALTH ? "Battery health is low" : "Temperature problem";
}

static void draw_battery_numbers(Canvas* canvas, const BatteryReading* b) {
    char left[24];
    char right[24];
    snprintf(left, sizeof(left), "Charge %u %%", b->charge);
    snprintf(right, sizeof(right), "%u.%02u V", b->millivolts / 1000, b->millivolts % 1000 / 10);
    draw_pair(canvas, LINE_1_Y, left, right);

    bool below_zero = b->temp_tenths < 0;
    unsigned tenths = below_zero ? -b->temp_tenths : b->temp_tenths;
    snprintf(left, sizeof(left), "Health %u %%", b->health);
    snprintf(right, sizeof(right), "%s%u.%u C", below_zero ? "-" : "", tenths / 10, tenths % 10);
    draw_pair(canvas, LINE_2_Y, left, right);
}

static void draw_battery(Canvas* canvas, const CheckState* s) {
    const BatteryReading* b = &s->battery;
    if(b->gauge_ok) {
        draw_battery_numbers(canvas, b);
    } else {
        // zeros would read as measurements
        draw_centered(canvas, LINE_1_Y, "The fuel gauge chip");
        draw_centered(canvas, LINE_2_Y, "does not answer.");
    }
    draw_bold_centered(canvas, VERDICT_Y, battery_verdict_text(b));
    elements_button_center(canvas, "Next");
}

static void draw_card_running(Canvas* canvas, const CardReading* card) {
    draw_centered(canvas, LINE_1_Y, "Writing and reading 64 KiB");
    elements_progress_bar(canvas, 4, 27, 120, card->progress / 100.0f);
    draw_centered(canvas, VERDICT_Y, "Please wait");
}

static void draw_card_done(Canvas* canvas, const CardReading* card) {
    char left[24];
    char right[24];
    if(card->error != CardErrorNoCard) {
        format_gib(left, sizeof(left), "Size", card->total_mib);
        format_gib(right, sizeof(right), "Free", card->free_mib);
        draw_pair(canvas, LINE_1_Y, left, right);
    }
    if(card->error == CardErrorNone) {
        // the unit sits in the title row: both speeds with a unit do not fit one line
        canvas_draw_str_aligned(canvas, 127, TITLE_Y, AlignRight, AlignBottom, "speed in KiB/s");
        snprintf(left, sizeof(left), "Write %lu", (unsigned long)card->write_kib_s);
        snprintf(right, sizeof(right), "Read %lu", (unsigned long)card->read_kib_s);
        draw_pair(canvas, LINE_2_Y, left, right);
    }
    draw_bold_centered(canvas, VERDICT_Y, check_card_error_text(card->error));
    elements_button_center(canvas, "Next");
}

static void draw_step(Canvas* canvas, const CheckState* s) {
    if(s->step == StepScreen) {
        draw_screen_step(canvas, s);
        return;
    }
    draw_step_title(canvas, s);
    switch(s->step) {
    case StepButtons:
        draw_buttons(canvas, s);
        break;
    case StepVibro:
        draw_question(
            canvas,
            "The motor gives a short",
            "pulse every second.",
            "Did it vibrate?",
            "No",
            "Yes");
        break;
    case StepLight: {
        char now[24];
        snprintf(now, sizeof(now), "Now: %s", colour_names[s->light_colour % 3]);
        draw_question(
            canvas, "Red, green and blue in turn.", now, "Saw three colours?", "No", "Yes");
        break;
    }
    case StepSound:
        draw_question(
            canvas, "Three short tones repeat.", "Volume may be off.", "Heard it?", "No", "Yes");
        break;
    case StepBattery:
        draw_battery(canvas, s);
        break;
    default:
        if(s->card.state == CardDone) {
            draw_card_done(canvas, &s->card);
        } else {
            draw_card_running(canvas, &s->card);
        }
        break;
    }
}

void check_draw_callback(Canvas* canvas, void* context) {
    CheckApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const CheckState* s = &app->s;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    switch(s->screen) {
    case ScreenIntro:
        draw_intro(canvas, s);
        break;
    case ScreenStep:
        draw_step(canvas, s);
        break;
    default:
        draw_summary(canvas, s);
        break;
    }
    furi_mutex_release(app->mutex);
}
