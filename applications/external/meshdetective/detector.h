/* LoRa preamble detector for a 1-bit FSK discriminator stream. Plain C, no Flipper code. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* One sample every 64 us. BW 62.5 kHz symbol: SF7 = 2048 us, SF8 = 4096 us. */
#define DETECTOR_SAMPLE_US 64u
#define DETECTOR_RING      512u /* power of two, >= window + period of SF8 */
#define DETECTOR_SF_COUNT  2u

typedef struct {
    uint16_t period; /* samples per symbol */
    uint16_t same_full; /* x[n] == x[n - period], counted over 4 symbols */
    uint16_t same_half; /* x[n] == x[n - period / 2] */
    uint16_t ones;
    uint16_t streak; /* consecutive samples that look like a preamble */
    uint16_t quiet; /* consecutive samples that do not */
    bool active; /* already reported this preamble */
} DetectorLane;

typedef struct {
    uint8_t ring[DETECTOR_RING];
    uint32_t n;
    DetectorLane lane[DETECTOR_SF_COUNT];
} Detector;

void detector_reset(Detector* d);

/* Feed one sample. Returns 7 or 8 when a new preamble of that SF is found, else 0. */
uint8_t detector_push(Detector* d, bool level);
