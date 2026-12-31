#pragma once

#include <furi.h>

/* A card with a processor that was moved is read again from the start. But it can also be lost at
 * the same place every time, when it goes silent instead of refusing a command. */

typedef struct {
    size_t position; // how much had been read when the card was lost
    uint32_t attempts; // that have failed there
    uint32_t start; // time of the first one
} ChipRetry;

/* To be called when the card was lost. Returns true if there is no point in reading it again. That
 * takes some time: a card that is still on its way to the antenna is lost at the start very often. */
bool chip_is_stuck(ChipRetry* retry, size_t position);
