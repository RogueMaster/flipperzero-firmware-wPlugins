#include "include/domain/dwi_reveal.h"

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

bool dwi_reveal_fixed(uint16_t pixel, uint16_t piece_permille, uint32_t seed) {
    return hash32((uint32_t)pixel ^ seed) % 1000u < piece_permille;
}

#define NOISE_FRAME_MIX    0x9E3779B9u
#define NOISE_DENSITY_MASK 3u

bool dwi_reveal_noise(uint16_t pixel, uint32_t frame, uint32_t seed) {
    return (hash32((uint32_t)pixel ^ seed ^ (frame * NOISE_FRAME_MIX)) & NOISE_DENSITY_MASK) == 0;
}
