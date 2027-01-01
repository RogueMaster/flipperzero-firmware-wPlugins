// Pocket Angler - small helpers shared by the game modules.

#include "game_internal.h"

uint32_t rng_next(GameState* state) {
    uint32_t x = state->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state->rng = x;
    return x;
}

void queue_sfx(GameState* state, uint32_t sfx) {
    // Cues are latched regardless of the sound toggle: sound_on / haptics_on
    // are applied by the device glue (play_sfx), so haptics can run with the
    // speaker off and a sound cue is never lost in the queue.
    state->pending_sfx |= sfx;
}

int32_t abs_i(int32_t v) {
    return v < 0 ? -v : v;
}

// Integer square root (floor) for distances in milli-pixel units.
// Exact integer square root. The common rope case fits in 32 bits (a segment
// is at most ~135 px = 135000 milli-units), so keep that path in 32-bit math
// and seed Newton's method from the bit length. Cortex-M4 has hardware 32-bit
// divide, so three Newton steps + an exact correction beat the 16-pass
// bit-by-bit loop; the result is still floor(sqrt(n)) bit-for-bit.
static uint32_t isqrt_u32(uint32_t n) {
    if(n == 0) return 0;
    uint32_t b = 31u - (uint32_t)__builtin_clz(n);
    uint32_t r = 1u << ((b + 2u) >> 1);
    r = (r + n / r) >> 1;
    r = (r + n / r) >> 1;
    r = (r + n / r) >> 1;
    // Starting from r >= sqrt(n), integer Newton stays at or above the floor,
    // so only downward correction is ever needed.
    while((uint64_t)r * r > n)
        r--;
    return r;
}

uint32_t isqrt_u64(uint64_t n) {
    if(n <= 0xFFFFFFFFull) return isqrt_u32((uint32_t)n);
    uint64_t res = 0;
    uint64_t bit = 1ull << ((63u - (uint32_t)__builtin_clzll(n)) & ~1u);
    while(bit != 0) {
        if(n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)res;
}

// Move (*x, *y) toward (tx, ty) by at most `step` milli-px along the
// dominant axis. Returns true once the target is reached.
bool move_toward(int32_t* x, int32_t* y, int32_t tx, int32_t ty, int32_t step) {
    int32_t dx = tx - *x;
    int32_t dy = ty - *y;
    int32_t ax = abs_i(dx);
    int32_t ay = abs_i(dy);
    int32_t m = ax > ay ? ax : ay;
    if(m <= step) {
        *x = tx;
        *y = ty;
        return true;
    }
    *x += (dx * step) / m;
    *y += (dy * step) / m;
    return false;
}
