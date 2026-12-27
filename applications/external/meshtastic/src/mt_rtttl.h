// RTTTL, the ringtone format a Meshtastic radio keeps for its External Notification
// module ("name:d=4,o=5,b=100:8e6,8d6,2p,c"). Pure C with no Flipper dependencies and no
// libm, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char* p; // the next note
    uint16_t whole_ms; // a whole note at the tune's tempo
    uint8_t duration; // the default: 4 = a quarter note
    uint8_t octave; // the default
} MtRtttl;

// Starts on a tune. False when the text is not RTTTL (it has to have its two colons).
bool mt_rtttl_begin(MtRtttl* tune, const char* text);

// The next note: its frequency in Hz (0 for a pause) and how long it lasts. False at the
// end, and at anything that is not a note (the tune ends there).
bool mt_rtttl_next(MtRtttl* tune, uint16_t* frequency, uint16_t* duration_ms);
