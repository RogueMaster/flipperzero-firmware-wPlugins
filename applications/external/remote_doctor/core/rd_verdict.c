#include "rd_verdict.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define PERCENT 100

/* Fewer presses could be one unlucky aim, not the remote. */
#define MIN_BUTTON_PRESSES            3
/* A Sony tap alone sends 3 frames; a hold must show more than a tap. */
#define MIN_HOLD_FRAMES               5
/* One garbled press in ten is more than bad aim: a worn contact under one button
 * makes its presses fail while the others stay clean. */
#define GARBLED_PRESS_FAULTY_PERCENT  10
/* When most presses fail, the cause is shared by every button: the battery, or
 * the remote's clock and LED that a low battery upsets. */
#define GARBLED_PRESS_BATTERY_PERCENT 80
/* A steady hold should decode nearly every frame; more misses than this point
 * at a sagging supply rather than at aim. */
#define GARBLED_FRAME_PERCENT         10
/* Remote clocks are crystals or ceramic resonators, good to about 1 percent.
 * The firmware tolerates only about 2 percent on an NEC header, so drift past
 * this is unusual, and RC-clocked remotes drift this way when their supply
 * sags. */
#define TIMING_WARN_PERCENT           4
/* The gap between repeats is set by the remote's clock and firmware; past this
 * the remote is struggling to keep its rhythm. */
#define INTERVAL_WARN_PERCENT         15
/* Repeats that end this far short of the asked-for hold suggest the remote gave
 * up (or the button was let go: the screen says to hold for the full time). */
#define HOLD_SHORT_PERCENT            80

/* Positive notes wait here until every problem is in, so problems come first. */
typedef struct {
    char texts[RD_REASONS_MAX][RD_REASON_TEXT_MAX];
    uint8_t count;
} Notes;

static void add_note(Notes* notes, const char* format, ...) {
    if(notes->count >= RD_REASONS_MAX) return;
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(notes->texts[notes->count++], RD_REASON_TEXT_MAX, format, arguments);
    va_end(arguments);
}

static void add_problem(RdVerdict* verdict, RdVerdictKind kind, const char* format, ...) {
    if(kind > verdict->kind) verdict->kind = kind;
    if(verdict->reason_count >= RD_REASONS_MAX) return;
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(verdict->reasons[verdict->reason_count++], RD_REASON_TEXT_MAX, format, arguments);
    va_end(arguments);
}

static void append_notes(RdVerdict* verdict, const Notes* notes) {
    for(uint8_t i = 0; i < notes->count && verdict->reason_count < RD_REASONS_MAX; i++) {
        memcpy(verdict->reasons[verdict->reason_count++], notes->texts[i], RD_REASON_TEXT_MAX);
    }
}

static int magnitude(int16_t value) {
    return value < 0 ? -value : value;
}

static bool has_enough_presses(const RdButtonTest* buttons) {
    return buttons && buttons->presses >= MIN_BUTTON_PRESSES;
}

static bool has_enough_frames(const RdHoldResult* hold) {
    return hold && hold->frames >= MIN_HOLD_FRAMES;
}

static void judge_buttons(const RdButtonTest* buttons, RdVerdict* verdict, Notes* notes) {
    const unsigned garbled = buttons->garbled_presses;
    const unsigned presses = buttons->presses;
    const unsigned percent = garbled * PERCENT / presses;
    if(garbled == 0) {
        add_note(notes, "%u presses, all clean", presses);
    } else if(percent >= GARBLED_PRESS_BATTERY_PERCENT) {
        add_problem(verdict, RdVerdictCheckBattery, "%u of %u presses garbled", garbled, presses);
    } else if(percent >= GARBLED_PRESS_FAULTY_PERCENT) {
        add_problem(verdict, RdVerdictFaultyButton, "%u of %u presses garbled", garbled, presses);
    } else {
        add_note(notes, "%u of %u presses garbled", garbled, presses);
    }
}

static void judge_timing(const RdHoldResult* hold, RdVerdict* verdict, Notes* notes) {
    if(!hold->has_timing) return;
    char words[RD_REASON_TEXT_MAX];
    rd_hold_timing_words(hold->timing_percent, words, sizeof(words));
    if(magnitude(hold->timing_percent) >= TIMING_WARN_PERCENT) {
        add_problem(verdict, RdVerdictCheckBattery, "Timing %s", words);
    } else {
        add_note(notes, "Timing ok (%s)", words);
    }
}

static void judge_interval(const RdHoldResult* hold, RdVerdict* verdict) {
    if(!hold->has_interval || hold->nominal_interval_us == 0) return;
    if(magnitude(hold->interval_percent) < INTERVAL_WARN_PERCENT) return;
    add_problem(
        verdict,
        RdVerdictCheckBattery,
        "Repeat gap %d%% %s",
        magnitude(hold->interval_percent) % 1000,
        hold->interval_percent > 0 ? "long" : "short");
}

static void judge_span(const RdHoldResult* hold, RdVerdict* verdict, Notes* notes) {
    char seconds[RD_REASON_TEXT_MAX];
    rd_hold_format_seconds(hold->span_ms, seconds, sizeof(seconds));
    if(hold->span_ms * PERCENT < (uint32_t)RD_HOLD_EXPECTED_MS * HOLD_SHORT_PERCENT) {
        add_problem(verdict, RdVerdictCheckBattery, "Repeats stop at %.10s", seconds);
    } else {
        add_note(notes, "Repeats steady to %.6s", seconds);
    }
}

static void judge_hold(const RdHoldResult* hold, RdVerdict* verdict, Notes* notes) {
    if(hold->garbled_percent >= GARBLED_FRAME_PERCENT) {
        add_problem(
            verdict, RdVerdictCheckBattery, "%u%% frames garbled", (unsigned)hold->garbled_percent);
    }
    judge_timing(hold, verdict, notes);
    judge_interval(hold, verdict);
    judge_span(hold, verdict, notes);
}

static void explain_missing_data(
    const RdButtonTest* buttons,
    const RdHoldResult* hold,
    RdVerdict* verdict) {
    if(buttons && buttons->presses > 0) {
        add_problem(
            verdict,
            RdVerdictNotEnoughData,
            "Only %u presses, need %u",
            buttons->presses,
            MIN_BUTTON_PRESSES);
    }
    if(hold && hold->frames > 0) {
        add_problem(verdict, RdVerdictNotEnoughData, "Hold: only %u frames", hold->frames);
    }
    if(verdict->reason_count == 0)
        add_problem(verdict, RdVerdictNotEnoughData, "Run a test first");
}

void rd_verdict_judge(const RdButtonTest* buttons, const RdHoldResult* hold, RdVerdict* verdict) {
    memset(verdict, 0, sizeof(*verdict));
    const bool use_buttons = has_enough_presses(buttons);
    const bool use_hold = has_enough_frames(hold);
    if(!use_buttons && !use_hold) {
        explain_missing_data(buttons, hold, verdict);
        return;
    }

    verdict->kind = RdVerdictHealthy;
    Notes notes = {0};
    if(use_buttons) judge_buttons(buttons, verdict, &notes);
    if(use_hold) judge_hold(hold, verdict, &notes);
    if(!use_buttons) add_note(&notes, "No button test yet");
    if(!use_hold) add_note(&notes, "No hold test yet");
    append_notes(verdict, &notes);
}

const char* rd_verdict_title(RdVerdictKind kind) {
    switch(kind) {
    case RdVerdictHealthy:
        return "Healthy";
    case RdVerdictCheckBattery:
        return "Check battery";
    case RdVerdictFaultyButton:
        return "Faulty button";
    default:
        return "Not enough data";
    }
}
