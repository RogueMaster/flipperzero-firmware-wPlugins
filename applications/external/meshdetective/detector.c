#include "detector.h"

#include <string.h>

/*
 * In FSK mode an unmodulated LoRa upchirp looks like a square wave: low while the
 * chirp is below the tuned centre, high while above. A preamble repeats it every
 * symbol, so the stream matches itself one symbol ago and does not match itself
 * half a symbol ago. Noise matches about 50% of the time at both lags.
 */

void detector_reset(Detector* d) {
    memset(d, 0, sizeof(*d));
    d->lane[0].period = 2048 / DETECTOR_SAMPLE_US;
    d->lane[1].period = 4096 / DETECTOR_SAMPLE_US;
}

static inline uint8_t at(const Detector* d, uint32_t i) {
    return d->ring[i & (DETECTOR_RING - 1)];
}

static bool lane_push(Detector* d, DetectorLane* l) {
    const uint32_t n = d->n;
    const uint32_t p = l->period;
    const uint32_t h = p / 2;
    const uint32_t w = p * 4;
    const uint8_t x = at(d, n);

    if(n >= p) l->same_full += (x == at(d, n - p));
    if(n >= h) l->same_half += (x == at(d, n - h));
    l->ones += x;

    if(n >= w) {
        const uint8_t old = at(d, n - w);
        l->ones -= old;
        if(n >= w + p) l->same_full -= (old == at(d, n - w - p));
        if(n >= w + h) l->same_half -= (old == at(d, n - w - h));
    }
    if(n < w + p) return false;

    /* Duty limits are wide because crystal offset shifts the centre crossing. */
    const bool match = l->same_full * 100u >= w * 85u &&
                       (l->same_full - (int)l->same_half) * 100 >= (int)(w * 30u) &&
                       l->ones * 100u >= w * 12u && l->ones * 100u <= w * 88u;

    if(match) {
        l->quiet = 0;
        if(l->streak < p) l->streak++;
        if(l->streak >= p && !l->active) {
            l->active = true;
            return true;
        }
    } else {
        l->streak = 0;
        if(l->quiet < w) l->quiet++;
        if(l->quiet >= w) l->active = false;
    }
    return false;
}

uint8_t detector_push(Detector* d, bool level) {
    uint8_t found = 0;
    d->ring[d->n & (DETECTOR_RING - 1)] = level;
    for(uint32_t i = 0; i < DETECTOR_SF_COUNT; i++) {
        if(lane_push(d, &d->lane[i])) found = 7 + i;
    }
    d->n++;
    /* Keep n from wrapping; subtracting a multiple of the ring size keeps indices valid. */
    if(d->n >= 0x40000000u) d->n -= 0x20000000u;
    return found;
}
