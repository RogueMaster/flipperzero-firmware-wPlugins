#include "include/domain/dwi_reveal.h"

#include <assert.h>
#include <stdio.h>

#define PIXELS 2048

static int count_fixed(uint16_t permille, uint32_t seed) {
    int fixed = 0;
    for(uint16_t px = 0; px < PIXELS; px++) {
        fixed += dwi_reveal_fixed(px, permille, seed);
    }
    return fixed;
}

static void test_reveal_known_counts(void) {
    assert(count_fixed(500, 12345) == 991);
    assert(count_fixed(137, 12345) == 266);
    assert(count_fixed(500, 0xC0FFEE) == 1022);
}

static int count_lit(uint32_t frame, uint32_t seed) {
    int lit = 0;
    for(uint16_t px = 0; px < PIXELS; px++) {
        lit += dwi_reveal_noise(px, frame, seed);
    }
    return lit;
}

static void test_noise_known_counts(void) {
    assert(count_lit(7, 12345) == 482);
    assert(count_lit(2, 9) == 471);
    assert(count_lit(3, 0xDEADBEEF) == 522);
}

int main(void) {
    test_reveal_known_counts();
    test_noise_known_counts();
    puts("test_dwi_reveal: ok");
    return 0;
}
