#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    HeightLevelShot,
    HeightTopShot,
    HeightResult
} HeightStage;
typedef enum {
    HeightOff,
    HeightArmed,
    HeightPreview,
    HeightDrain,
    HeightCapture
} HeightStream;
typedef struct {
    HeightStage stage;
    HeightStream stream;
    float horizontal_mm, rise_mm, elevation_deg;
    float baseline[3];
    bool flat_mode;
    uint32_t slant_mm;
} HeightReading;

void height_trigger(HeightReading* h, bool centered, uint32_t stable_ms, bool ok);
bool height_frame(HeightReading* h);

/* Result shots replace only the top measurement, retaining the first baseline. */
bool height_record(HeightReading* reading, uint32_t distance, float angle, const float gravity[3]);
