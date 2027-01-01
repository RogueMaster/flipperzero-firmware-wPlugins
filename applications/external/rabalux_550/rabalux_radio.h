// Internal CC1101 radio: repeats one code until it is stopped
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t code;
    uint8_t step;
} RabaluxRadio;

// Returns false if sending is not allowed. The radio struct must stay valid until the stop.
bool rabalux_radio_start(RabaluxRadio* radio, uint32_t code);
// Only call it after a successful start
void rabalux_radio_stop(void);
