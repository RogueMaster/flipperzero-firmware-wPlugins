#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RS41_MIN_HZ     400000000
#define RS41_MAX_HZ     406000000
#define RS41_STEP_HZ        10000
#define RS41_DEFAULT_HZ 403920000
#define RS41_HUNT_BINS ((RS41_MAX_HZ - RS41_MIN_HZ) / RS41_STEP_HZ + 1)

typedef enum {
    Rs41HuntPriority,
    Rs41HuntSweep,
    Rs41HuntCandidate,
    Rs41HuntLocked,
} Rs41HuntPhase;

/* Owned by the radio thread. All times are unsigned millisecond ticks. */
typedef struct {
    Rs41HuntPhase phase;
    int32_t frequency_hz;
    int32_t selected_hz;
    uint32_t since;
    char serial[9];
    unsigned priority;
    int threshold;
    int8_t rssi[RS41_HUNT_BINS];
} Rs41Hunt;

void rs41_hunt_start(Rs41Hunt* hunt, int32_t selected_hz, uint32_t now);
void rs41_hunt_sample(Rs41Hunt* hunt, int8_t rssi, uint32_t now);
/* True when the current receive attempt has expired and the radio must retune. */
bool rs41_hunt_expire(Rs41Hunt* hunt, uint32_t now);
/* Call only for a CRC-checked STATUS block. Ignore unrelated IDs while tracking. */
bool rs41_hunt_accept(Rs41Hunt* hunt, const char id[9], uint32_t now);
