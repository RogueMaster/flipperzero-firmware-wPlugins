/* cc -std=c11 -Wall -Wextra -Werror rs41_hunt.c tests/test_hunt.c -o /tmp/test_hunt */
#include "../rs41_hunt.h"
#include <assert.h>

static void start_sweep(Rs41Hunt* h) {
    rs41_hunt_start(h, 403920000, 0);
    assert(h->phase == Rs41HuntPriority && h->frequency_hz == 403920000);
    assert(!rs41_hunt_expire(h, 2199));
    assert(rs41_hunt_expire(h, 2200) && h->frequency_hz == 403700000);
    assert(rs41_hunt_expire(h, 4400) && h->phase == Rs41HuntSweep);
    assert(!rs41_hunt_accept(h, "X1234567", 4401));
}

int main(void) {
    Rs41Hunt h;
    rs41_hunt_start(&h, 402310000, 0);
    assert(h.frequency_hz == 402310000);
    assert(rs41_hunt_expire(&h, 2200) && h.frequency_hz == 403920000);
    assert(rs41_hunt_expire(&h, 4400) && h.frequency_hz == 403700000);

    start_sweep(&h);
    for(int i = 0; i <= 600; i++) {
        assert(h.phase == Rs41HuntSweep && h.frequency_hz == 400000000 + i * 10000);
        /* A flat-topped interferer, a weaker sonde and two band edges. */
        int rssi = -110;
        if(i >= 90 && i <= 94) rssi = -61;
        if(i == 237) rssi = -80;
        if(i == 0 || i == 600) rssi = -88;
        rs41_hunt_sample(&h, rssi, 4400 + i * 6);
    }
    assert(h.phase == Rs41HuntCandidate && h.frequency_hz == 400920000);
    assert(!rs41_hunt_accept(&h, "INVALID!", 9000));
    assert(rs41_hunt_expire(&h, 10200) && h.frequency_hz == 402370000);
    assert(rs41_hunt_expire(&h, 12400) && h.frequency_hz == 400000000);
    assert(rs41_hunt_expire(&h, 14600) && h.frequency_hz == 406000000);
    assert(rs41_hunt_expire(&h, 16800) && h.phase == Rs41HuntPriority);

    start_sweep(&h);
    for(int i = 0; i <= 600; i++)
        rs41_hunt_sample(&h, -97, 4400 + i * 6);
    assert(h.phase == Rs41HuntPriority && h.frequency_hz == 403920000);

    /* Expiration must also work across a 32-bit tick wrap. */
    uint32_t t = UINT32_MAX - 2000U;
    rs41_hunt_start(&h, 403700000, t);
    assert(rs41_hunt_accept(&h, "X1234567", t + 500));
    assert(h.phase == Rs41HuntLocked);
    assert(rs41_hunt_accept(&h, "X1234567", t + 1500));
    assert(!rs41_hunt_accept(&h, "Y1234567", t + 5000));
    assert(!rs41_hunt_expire(&h, t + 9499));
    assert(rs41_hunt_expire(&h, t + 9500));
    assert(h.phase == Rs41HuntPriority && !h.serial[0]);
    assert(rs41_hunt_expire(&h, t + 11700) && h.frequency_hz == 403920000);
    assert(rs41_hunt_expire(&h, t + 13900) && h.phase == Rs41HuntSweep);
}
