// Host test for vbe_num.c:  gcc -Wall -Wextra -I.. ../flipper-apps/value-block-editor/vbe_num.c test_vbe_num.c -o /tmp/t && /tmp/t
#include "../vbe_num.h"
#include <stdio.h>
#include <string.h>

static int fails = 0, checks = 0;
#define CHECK(c)                                        \
    do {                                                \
        checks++;                                       \
        if(!(c)) {                                      \
            fails++;                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
        }                                               \
    } while(0)

static const char* str(VbeNum n) {
    static char b[4][32];
    static int i;
    i = (i + 1) & 3;
    vbe_num_to_str(n, b[i], 32);
    return b[i];
}
static VbeNum N(bool neg, uint64_t m) {
    VbeNum n = {neg, m};
    return n;
}

int main(void) {
    const uint8_t lens[] = {1, 2, 3, 4, 8};
    for(int li = 0; li < 5; li++)
        for(int le = 0; le < 2; le++)
            for(int sg = 0; sg < 2; sg++) {
                VbeField f = {1, 0, 16 - lens[li], lens[li], le, sg}; // at the end of the block
                CHECK(vbe_field_is_valid(&f));
                VbeNum mn, mx;
                vbe_field_range(&f, &mn, &mx);
                uint8_t b[16];
                // round-trip at min, max, 0, 1
                VbeNum vals[4] = {mn, mx, N(false, 0), N(false, 1)};
                for(int k = 0; k < 4; k++) {
                    memset(b, 0xAA, 16);
                    CHECK(vbe_field_encode(b, &f, vals[k]));
                    VbeNum d = vbe_field_decode(b, &f);
                    CHECK(d.neg == vals[k].neg && d.mag == vals[k].mag);
                    for(int i = 0; i < f.offset; i++)
                        CHECK(b[i] == 0xAA); // outside bytes untouched
                }
                // one past the range is refused and leaves the block alone
                memset(b, 0x11, 16);
                VbeNum over = mx;
                over.mag += 1;
                if(mx.mag != UINT64_MAX) {
                    CHECK(!vbe_field_encode(b, &f, over));
                }
                if(sg) {
                    VbeNum under = mn;
                    under.mag += 1;
                    CHECK(!vbe_field_encode(b, &f, under));
                } else {
                    CHECK(!vbe_field_encode(b, &f, N(true, 1)));
                }
                for(int i = 0; i < 16; i++)
                    CHECK(b[i] == 0x11);
            }

    // byte order
    {
        VbeField f = {1, 0, 0, 2, 1, 0};
        uint8_t b[16] = {0x34, 0x12};
        VbeNum d = vbe_field_decode(b, &f);
        CHECK(d.mag == 0x1234);
        f.little_endian = 0;
        d = vbe_field_decode(b, &f);
        CHECK(d.mag == 0x3412);
    }
    // signed 3 bytes
    {
        VbeField f = {1, 0, 0, 3, 1, 1};
        uint8_t b[16] = {0xFF, 0xFF, 0xFF};
        VbeNum d = vbe_field_decode(b, &f);
        CHECK(d.neg && d.mag == 1);
    }
    {
        VbeField f = {1, 0, 0, 8, 1, 1};
        uint8_t b[16];
        memset(b, 0xFF, 8);
        VbeNum d = vbe_field_decode(b, &f);
        CHECK(d.neg && d.mag == 1);
        memset(b, 0, 16);
        b[7] = 0x80;
        d = vbe_field_decode(b, &f);
        CHECK(d.neg && d.mag == 9223372036854775808ULL);
        CHECK(strcmp(str(d), "-9223372036854775808") == 0);
    }
    {
        VbeField f = {1, 0, 8, 8, 1, 0};
        uint8_t b[16];
        memset(b, 0xFF, 16);
        VbeNum d = vbe_field_decode(b, &f);
        CHECK(strcmp(str(d), "18446744073709551615") == 0);
    }

    // validation
    {
        VbeField f = {1, 3, 0, 1, 1, 0};
        CHECK(!vbe_field_is_valid(&f));
        f.block = 2;
        f.offset = 15;
        f.length = 2;
        CHECK(!vbe_field_is_valid(&f));
        f.length = 5;
        f.offset = 0;
        CHECK(!vbe_field_is_valid(&f));
        f.length = 1;
        f.sector = 16;
        CHECK(!vbe_field_is_valid(&f));
    }

    // stepping without overflow
    {
        VbeNum mn = N(false, 0), mx = N(false, 255), o;
        CHECK(
            vbe_num_step(N(false, 250), true, 1000, mn, mx, &o) == VbeStepChanged && o.mag == 255);
        CHECK(vbe_num_step(N(false, 255), true, 1, mn, mx, &o) == VbeStepAtMax);
        CHECK(
            vbe_num_step(N(false, 5), false, 1000, mn, mx, &o) == VbeStepChanged && o.mag == 0 &&
            !o.neg);
        CHECK(vbe_num_step(N(false, 0), false, 1, mn, mx, &o) == VbeStepAtMin);
    }
    {
        VbeNum mn = N(true, 128), mx = N(false, 127), o;
        CHECK(
            vbe_num_step(N(false, 3), false, 10, mn, mx, &o) == VbeStepChanged && o.neg &&
            o.mag == 7);
        CHECK(
            vbe_num_step(N(true, 3), true, 10, mn, mx, &o) == VbeStepChanged && !o.neg &&
            o.mag == 7);
        CHECK(
            vbe_num_step(N(true, 3), true, 3, mn, mx, &o) == VbeStepChanged && !o.neg &&
            o.mag == 0);
        CHECK(
            vbe_num_step(N(true, 120), false, 100, mn, mx, &o) == VbeStepChanged && o.neg &&
            o.mag == 128);
        CHECK(vbe_num_step(N(true, 128), false, 1, mn, mx, &o) == VbeStepAtMin);
        CHECK(
            vbe_num_step(N(false, 120), true, 2147483647u, mn, mx, &o) == VbeStepChanged &&
            o.mag == 127);
        CHECK(
            vbe_num_step(N(false, 3), false, 2147483647u, mn, mx, &o) == VbeStepChanged && o.neg &&
            o.mag == 128);
    }
    {
        VbeField f = {1, 0, 0, 8, 1, 0};
        VbeNum mn, mx, o;
        vbe_field_range(&f, &mn, &mx);
        CHECK(
            vbe_num_step(N(false, UINT64_MAX - 5), true, 2147483647u, mn, mx, &o) ==
                VbeStepChanged &&
            o.mag == UINT64_MAX);
        CHECK(vbe_num_step(mx, true, 1, mn, mx, &o) == VbeStepAtMax);
    }
    {
        VbeField f = {1, 0, 0, 8, 1, 1};
        VbeNum mn, mx, o;
        vbe_field_range(&f, &mn, &mx);
        CHECK(vbe_num_step(mx, true, 1, mn, mx, &o) == VbeStepAtMax);
        CHECK(vbe_num_step(mn, false, 2147483647u, mn, mx, &o) == VbeStepAtMin);
        CHECK(
            vbe_num_step(N(true, 9223372036854775807ULL), false, 5, mn, mx, &o) ==
                VbeStepChanged &&
            o.mag == 9223372036854775808ULL);
    }

    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
