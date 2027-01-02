#pragma once

#include <stddef.h>
#include <stdint.h>

#define RAW_MIN_TIMINGS 12 // anything shorter is noise
#define RAW_FRAME_GAP   6000 // us of silence that ends a frame

// Fingerprint of an unknown remote button, 0 = too short. Timings alternate mark, space, mark...
// Compares each timing with the previous one of the same kind, so small timing drift does not matter.
// Only the first frame counts: holding the button longer just adds copies after it.
static inline uint32_t raw_hash(const uint32_t* timings, size_t count) {
    if(count < RAW_MIN_TIMINGS) return 0;
    uint32_t hash = 2166136261u;
    for(size_t i = 2; i < count; i++) {
        if(i % 2 == 1 && i >= RAW_MIN_TIMINGS && timings[i] > RAW_FRAME_GAP) break;
        uint32_t before = timings[i - 2];
        uint32_t step = 1;
        if(timings[i] * 5 < before * 4) step = 0;
        if(before * 5 < timings[i] * 4) step = 2;
        hash = (hash ^ step) * 16777619u;
    }
    return hash ? hash : 1;
}
