#pragma once

#include "ss_types.h"

/* Keeps the newest SS_PULSE_MAX pulses; older ones are overwritten. */
typedef struct {
    int32_t data[SS_PULSE_MAX];
    uint16_t head; /* next slot to write */
    uint16_t count;
    bool wrapped;
} SsPulseRing;

void ss_pulse_ring_reset(SsPulseRing* ring);
void ss_pulse_ring_push(SsPulseRing* ring, bool level, uint32_t duration_us);
void ss_pulse_ring_copy_to(const SsPulseRing* ring, SsCapture* capture);
