#pragma once

#include <stddef.h>

#include "rd_signal.h"

/* The hold test asks for this long a hold. */
#define RD_HOLD_EXPECTED_MS 3000

#define RD_HOLD_LINES_MAX     6
#define RD_HOLD_LINE_TEXT_MAX 32

typedef struct {
    char protocol[RD_PROTOCOL_NAME_MAX]; /* empty when nothing decoded */
    uint16_t frames;
    uint16_t decoded_frames;
    uint16_t garbled_frames;
    uint16_t repeat_frames; /* decoded frames after the first */
    uint8_t garbled_percent;
    bool has_interval; /* two frames or more */
    uint32_t interval_us; /* average frame start to frame start */
    uint32_t nominal_interval_us; /* 0 when the protocol's period is unknown */
    int16_t interval_percent; /* vs nominal; positive is longer */
    bool has_timing;
    int16_t timing_percent; /* positive is slower */
    uint32_t span_ms; /* first frame start to last frame end */
} RdHoldResult;

void rd_hold_measure(const RdSignal* signal, RdHoldResult* result);

/* The result as short screen lines; returns how many were written. */
uint8_t rd_hold_format_lines(
    const RdHoldResult* result,
    char lines[RD_HOLD_LINES_MAX][RD_HOLD_LINE_TEXT_MAX]);

/* "5% slow", "3% fast" or "on time". */
void rd_hold_timing_words(int16_t percent, char* text, size_t size);

/* "1.6 s", rounded to tenths. */
void rd_hold_format_seconds(uint32_t milliseconds, char* text, size_t size);
