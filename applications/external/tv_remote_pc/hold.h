#pragma once

#include <stdbool.h>
#include <stdint.h>

// Remotes send the same code many times per press, and some (Sony) never flag the copies as repeats.
#define HOLD_GAP_MS   150 // longest pause between copies within one press
#define HOLD_DELAY_MS 400 // how long a button is held before volume starts stepping

typedef struct {
    int key; // -1 = none
    uint32_t first;
    uint32_t last;
} Hold;

// Returns true when a received code should be sent to the computer
static inline bool
    hold_should_send(Hold* hold, int key, bool repeat, bool repeatable, uint32_t now) {
    bool held = hold->key == key && (repeat || now - hold->last < HOLD_GAP_MS);
    hold->last = now;
    if(!held) {
        hold->key = key;
        hold->first = now;
        return true;
    }
    return repeatable && now - hold->first >= HOLD_DELAY_MS;
}
