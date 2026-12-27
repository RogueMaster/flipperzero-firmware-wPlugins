// Host test for mt_rtttl. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_rtttl.h"

#include <assert.h>
#include <stdio.h>

static void next_is(MtRtttl* tune, uint16_t want_hz, uint16_t want_ms) {
    uint16_t hz = 1, ms = 0;
    assert(mt_rtttl_next(tune, &hz, &ms));
    if(hz != want_hz || ms != want_ms) {
        printf("note %u Hz %u ms, want %u Hz %u ms\n", hz, ms, want_hz, want_ms);
        assert(0);
    }
}

int main(void) {
    MtRtttl tune;
    uint16_t hz, ms;

    // b=120: a whole note is 2000 ms
    assert(mt_rtttl_begin(&tune, "test:d=4,o=5,b=120:a4,8c,c#,2p,16e6.,b#,4a.4,g_"));
    next_is(&tune, 440, 500);
    next_is(&tune, 523, 250); // c5
    next_is(&tune, 554, 500); // c#5
    next_is(&tune, 0, 1000);
    next_is(&tune, 1318, 187); // e6, a sixteenth and a half
    next_is(&tune, 1046, 500); // b#5 is c6
    next_is(&tune, 440, 750); // the dot before the octave
    next_is(&tune, 831, 500); // g# as g_
    assert(!mt_rtttl_next(&tune, &hz, &ms));
    assert(!mt_rtttl_next(&tune, &hz, &ms));

    // the firmware's own default ringtone starts: f6 for a 32nd at b=565, then a pause
    assert(mt_rtttl_begin(&tune, "24:d=32,o=5,b=565:f6,p,f6,4p,p,f6,p,f6,2p,p,b6"));
    next_is(&tune, 1397, 13);
    next_is(&tune, 0, 13);
    next_is(&tune, 1397, 13);
    next_is(&tune, 0, 106);
    // the defaults, spaces, capitals, and settings in any order or missing
    assert(mt_rtttl_begin(&tune, "x:: C , 8D"));
    next_is(&tune, 1046, 952); // c6, a quarter at b=63
    next_is(&tune, 1175, 476);
    assert(mt_rtttl_begin(&tune, "x:B=240, O=4:c"));
    next_is(&tune, 262, 250);
    assert(mt_rtttl_begin(&tune, "x:o=3,b=60:c,c8"));
    next_is(&tune, 131, 1000);
    next_is(&tune, 4186, 1000);

    // not RTTTL, an empty tune, and a tune that turns to junk
    assert(!mt_rtttl_begin(&tune, ""));
    assert(!mt_rtttl_begin(&tune, "no colons here"));
    assert(!mt_rtttl_begin(&tune, "one:colon"));
    assert(mt_rtttl_begin(&tune, "x:b=100:"));
    assert(!mt_rtttl_next(&tune, &hz, &ms));
    assert(
        mt_rtttl_begin(&tune, "x:b=0,d=0,o=99:c,?,c")); // out-of-range settings keep the defaults
    next_is(&tune, 1046, 952);
    assert(!mt_rtttl_next(&tune, &hz, &ms));
    assert(mt_rtttl_begin(&tune, "x:b=100:999c"));
    assert(!mt_rtttl_next(&tune, &hz, &ms));

    printf("test_rtttl: ok\n");
    return 0;
}
