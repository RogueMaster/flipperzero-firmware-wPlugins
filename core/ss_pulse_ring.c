#include "ss_pulse_ring.h"

#include <string.h>

void ss_pulse_ring_reset(SsPulseRing* ring) {
    memset(ring, 0, sizeof(*ring));
}

void ss_pulse_ring_push(SsPulseRing* ring, bool level, uint32_t duration_us) {
    const int32_t duration = duration_us > INT32_MAX ? INT32_MAX : (int32_t)duration_us;
    ring->data[ring->head] = level ? duration : -duration;
    ring->head = (ring->head + 1) % SS_PULSE_MAX;
    if(ring->count < SS_PULSE_MAX) {
        ring->count++;
    } else {
        ring->wrapped = true;
    }
}

void ss_pulse_ring_copy_to(const SsPulseRing* ring, SsCapture* capture) {
    const uint16_t oldest = (ring->head + SS_PULSE_MAX - ring->count) % SS_PULSE_MAX;
    for(uint16_t i = 0; i < ring->count; i++)
        capture->pulses[i] = ring->data[(oldest + i) % SS_PULSE_MAX];
    capture->pulse_count = ring->count;
    capture->pulses_truncated = ring->wrapped;
}
