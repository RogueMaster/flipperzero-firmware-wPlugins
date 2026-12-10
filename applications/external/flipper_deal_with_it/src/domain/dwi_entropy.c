#include "include/domain/dwi_entropy.h"

#include <string.h>

#define PICK_RETRIES 32

static uint32_t rotl(uint32_t x, int k) {
    return (x << k) | (x >> (32 - k));
}

static uint32_t next(DwiPool* p) {
    uint32_t result = rotl(p->s[1] * 5u, 7) * 9u;
    uint32_t t = p->s[1] << 9;
    p->s[2] ^= p->s[0];
    p->s[3] ^= p->s[1];
    p->s[1] ^= p->s[2];
    p->s[0] ^= p->s[3];
    p->s[2] ^= t;
    p->s[3] = rotl(p->s[3], 11);
    return result;
}

static void keep_alive(DwiPool* p) {
    if((p->s[0] | p->s[1] | p->s[2] | p->s[3]) == 0) {
        p->s[0] = 1;
    }
}

static uint32_t splitmix(uint32_t* x) {
    uint32_t z = (*x += 0x9E3779B9u);
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    return z ^ (z >> 16);
}

void dwi_pool_init(DwiPool* p, uint32_t trng_seed) {
    p->sensor_events = 0;
    uint32_t x = trng_seed;
    for(int i = 0; i < 4; i++) {
        p->s[i] = splitmix(&x);
    }
    p->s[0] |= 1u;
}

void dwi_pool_mix(DwiPool* p, uint32_t sample) {
    p->s[0] ^= sample;
    keep_alive(p);
    (void)next(p);
    p->sensor_events++;
}

uint16_t dwi_pool_pick(DwiPool* p, uint32_t trng, uint16_t n) {
    p->s[0] ^= trng;
    keep_alive(p);
    if(n == 0) {
        return 0;
    }
    uint32_t reject_below = (0u - (uint32_t)n) % n;
    uint32_t r;
    do {
        r = next(p);
    } while(r < reject_below);
    return (uint16_t)(r % n);
}

static bool is_recent(const DwiRecent* r, uint8_t column, uint16_t v, uint8_t avoid) {
    for(uint8_t i = 0; i < avoid; i++) {
        uint8_t idx = (uint8_t)((r->head[column] + DWI_RECENT - 1 - i) % DWI_RECENT);
        if(r->last[column][idx] == v) {
            return true;
        }
    }
    return false;
}

uint16_t
    dwi_pick_fresh(DwiPool* p, DwiRecent* r, uint8_t column, uint32_t (*trng)(void), uint16_t n) {
    if(n == 0) {
        return 0;
    }
    uint8_t avoid = r->len[column];
    // avoid == n - 1 assigns the same value.
    // mull-ignore-next: cxx_gt_to_ge
    if(avoid > n - 1) {
        avoid = (uint8_t)(n - 1);
    }
    uint16_t v = dwi_pool_pick(p, trng(), n);
    for(int i = 0; i < PICK_RETRIES && is_recent(r, column, v, avoid); i++) {
        v = dwi_pool_pick(p, trng(), n);
    }
    /* At most n - 1 values are excluded, so the scan always finds a free one. */
    while(is_recent(r, column, v, avoid)) {
        v = (uint16_t)((v + 1) % n);
    }
    r->last[column][r->head[column]] = v;
    r->head[column] = (uint8_t)((r->head[column] + 1) % DWI_RECENT);
    if(r->len[column] < DWI_RECENT) {
        r->len[column]++;
    }
    return v;
}

void dwi_recent_init(DwiRecent* r) {
    memset(r, 0, sizeof(*r));
}
