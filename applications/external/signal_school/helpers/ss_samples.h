#pragma once

#include <stddef.h>
#include <stdint.h>

/* A made-up remote press, stored as the pulses a radio would deliver. */
typedef struct {
    const char* title;
    const int32_t* pulses; /* microseconds; + is high, - is low */
    uint16_t pulse_count;
} SsSample;

size_t ss_sample_count(void);
const SsSample* ss_sample_get(size_t index);
