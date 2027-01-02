// Runs on the computer: gcc test_hold.c -o test_hold && ./test_hold
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "hold.h"
#include "raw_hash.h"

static int press(Hold* h, int key, bool flagged, bool repeatable, uint32_t start, int n, int gap) {
    int sent = 0;
    for(int i = 0; i < n; i++)
        sent += hold_should_send(h, key, flagged && i > 0, repeatable, start + i * gap);
    return sent;
}

// Two frames of a made-up 16 bit remote, drift in percent
static uint32_t signal_hash(int bits, int drift, size_t count) {
    uint32_t t[72];
    for(int f = 0; f < 2; f++) {
        uint32_t* p = t + f * 36;
        p[0] = 9000, p[1] = 4500;
        for(int i = 0; i < 16; i++) {
            p[2 + i * 2] = 560;
            p[3 + i * 2] = (bits >> i & 1) ? 1690 : 560;
        }
        p[34] = 560, p[35] = 40000;
    }
    for(int i = 0; i < 72; i++)
        t[i] = t[i] * (100 + (i % 3 - 1) * drift) / 100;
    return raw_hash(t, count);
}

int main(void) {
    assert(signal_hash(0x1234, 0, 35) == signal_hash(0x1234, 8, 35)); // timing drift
    assert(signal_hash(0x1234, 0, 35) == signal_hash(0x1234, 0, 71)); // held longer
    assert(signal_hash(0x1234, 0, 35) != signal_hash(0x1235, 0, 35)); // other button
    assert(signal_hash(0x1234, 0, 8) == 0); // noise

    Hold h = {.key = -1};
    assert(press(&h, 0, false, false, 1000, 3, 45) == 1); // Sony tap: three unflagged copies
    assert(press(&h, 0, false, false, 2000, 3, 45) == 1); // second tap counts again
    assert(press(&h, 1, false, false, 2100, 1, 45) == 1); // another button right after
    assert(press(&h, 0, true, false, 3000, 20, 108) == 1); // holding play toggles once
    assert(press(&h, 0, true, false, 9000, 3, 300) == 1); // lost frames mid-hold
    assert(press(&h, 4, true, true, 20000, 2, 108) == 1); // volume tap is one step
    assert(press(&h, 4, true, true, 30000, 10, 108) == 7); // volume steps while held
    assert(press(&h, 2, false, false, UINT32_MAX - 50, 3, 45) == 1); // tick counter wraps
    puts("ok");
    return 0;
}
