#pragma once
#include <stdint.h>
#include <string.h>
static inline size_t fixture_key(uint8_t* f, unsigned msg, unsigned station) {
    memset(f, 0, 256);
    const uint8_t ap[] = {2, 0, 0, 0, 0, 1}, sta[] = {2, 0, 0, 0, 0, (uint8_t)station};
    bool from_ap = msg == 1 || msg == 3;
    f[0] = 8;
    f[1] = from_ap ? 2 : 1;
    memcpy(f + 4, from_ap ? sta : ap, 6);
    memcpy(f + 10, from_ap ? ap : sta, 6);
    memcpy(f + 16, ap, 6);
    const uint8_t llc[] = {170, 170, 3, 0, 0, 0, 136, 142};
    memcpy(f + 24, llc, 8);
    uint8_t* e = f + 32;
    e[0] = 2;
    e[1] = 3;
    e[3] = 95;
    e[4] = 2;
    unsigned flags[] = {0, 0x8a, 0x10a, 0x3ca, 0x30a};
    e[5] = (uint8_t)(flags[msg] >> 8);
    e[6] = (uint8_t)flags[msg];
    e[16] = msg > 2 ? 2 : 1;
    memset(e + 17, msg == 2 ? 0x22 : 0x11, 32);
    if(msg != 1)
        memset(e + 81, 0x33, 16);
    if(msg == 2) {
        const uint8_t rsn[] = {48, 20,  1, 0, 0, 15, 172, 4,   1, 0, 0,
                               15, 172, 4, 1, 0, 0,  15,  172, 2, 0, 0};
        memcpy(e + 99, rsn, sizeof(rsn));
        e[3] += sizeof(rsn);
        e[98] = sizeof(rsn);
        return 131 + sizeof(rsn);
    }
    return 131;
}
static inline size_t fixture_beacon(uint8_t* f) {
    memset(f, 0, 256);
    const uint8_t ap[] = {2, 0, 0, 0, 0, 1};
    f[0] = 0x80;
    memset(f + 4, 255, 6);
    memcpy(f + 10, ap, 6);
    memcpy(f + 16, ap, 6);
    f[37] = 4;
    memcpy(f + 38, "test", 4);
    return 42;
}
