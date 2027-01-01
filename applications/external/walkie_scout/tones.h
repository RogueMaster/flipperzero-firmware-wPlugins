#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TONES_SEGMENTS_MAX 400

/* One stretch of a single tone; freq_hz == 0 means silence. */
typedef struct {
    uint16_t freq_hz;
    uint16_t ms;
} ToneSegment;

typedef struct {
    ToneSegment segments[TONES_SEGMENTS_MAX];
    size_t count;
    /* playback state */
    size_t index;
    uint32_t half_cycles_left;
    uint32_t half_us;
    bool level;
} ToneSequence;

/* Call signal: a short two-tone ring. */
void tones_build_beep(ToneSequence* seq);

/* Morse code for `text` (A-Z, 0-9 and . , ? /). Other characters are skipped.
 * Returns false if there is nothing to send or it does not fit. */
bool tones_build_morse(ToneSequence* seq, const char* text, uint8_t wpm);

uint32_t tones_duration_ms(const ToneSequence* seq);

void tones_rewind(ToneSequence* seq);

/* Next radio level and how long to hold it. Returns false at the end.
 * Called from an interrupt, so it must stay short and must not allocate. */
bool tones_next(ToneSequence* seq, bool* level, uint32_t* duration_us);
