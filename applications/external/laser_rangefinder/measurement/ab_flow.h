#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    AbZero,
    AbAimA,
    AbAimB,
    AbDone,
    AbLost
} AbStage;
typedef struct {
    AbStage stage;
    uint32_t a_mm, b_mm;
    float angle_deg, span_mm;
    uint8_t seconds_left;
    uint8_t zero_progress;
    bool approximate;
} AbReading;

typedef struct {
    float bias[3], previous[3], ray[3], shot_ray[3], average[3];
    float sum[3], blocks[8][3], squared, peak;
    uint32_t last, started, quiet;
    unsigned samples, count, slot;
    bool seen, moved;
} AbTracker;

/* All times are monotonic milliseconds, including across uint32_t wrap. */
void ab_reset(AbTracker* t, AbReading* r, uint32_t now);
bool ab_restart(AbTracker* t, AbReading* r, uint32_t now);
void ab_update(AbTracker* t, AbReading* r, uint32_t now, const float* dps, bool busy);
bool ab_begin(AbTracker* t, const AbReading* r, uint32_t now);
bool ab_accept(AbTracker* t, AbReading* r, uint32_t now, uint32_t mm);

typedef enum {
    AbOff,
    AbAuto,
    AbPreview,
    AbDrain,
    AbCapture
} AbStream;
/* Drop the in-flight result at keypress. Use the next full measurement. */
AbStream ab_next_frame(AbStream stream);
bool ab_auto_ready(AbStream stream, AbStage stage, bool ready);
bool ab_point_matches(AbStage stage, bool point_a);
