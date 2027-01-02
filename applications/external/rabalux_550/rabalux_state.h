// Estimate of what the lamp does, from the buttons that were sent. The lamp never answers, so lost
// signals and other remotes make it wrong until the next known point.
// Plain C without Flipper dependencies, so it can be tested on a computer.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RABALUX_MODES             19
#define RABALUX_BRIGHTNESS_LEVELS 5
#define RABALUX_SPEED_LEVELS      6

// The level is somewhere from min to max. The lamp stops at both ends, so every step narrows it.
typedef struct {
    uint8_t min;
    uint8_t max;
} RabaluxRange;

typedef struct {
    RabaluxRange brightness; // From 1
    RabaluxRange speed; // From 1
    uint8_t mode; // From 1, or one of the two below
    bool off;
} RabaluxState;

#define RABALUX_MODE_AUTO    0 // Mode + goes to the first mode, Mode - to the last
#define RABALUX_MODE_UNKNOWN 0xFF

void rabalux_state_reset(RabaluxState* state);

// For a state that was loaded from a file
bool rabalux_state_is_valid(const RabaluxState* state);

// Call after a button was sent, index 0-20
void rabalux_state_update(RabaluxState* state, uint8_t index);

// Name of a button, for Dim, Speed and Mode with the estimate if it is known: "Dim + 3/5?"
void rabalux_state_title(const RabaluxState* state, uint8_t index, char* text, size_t size);
