#include "include/domain/dwi_entropy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t fake_state;

static uint32_t fake_trng(void) {
    fake_state = fake_state * 1664525u + 1013904223u;
    return fake_state;
}

typedef struct {
    uint32_t before[4];
    uint32_t sample;
    uint32_t after[4];
} MixCase;

typedef struct {
    uint32_t before[4];
    uint32_t trng;
    uint16_t n;
    uint16_t value;
    uint32_t after[4];
} PickCase;

static void assert_state(const DwiPool* p, const uint32_t expected[4]) {
    for(int i = 0; i < 4; i++) {
        assert(p->s[i] == expected[i]);
    }
}

static void test_init_known_state(void) {
    static const uint32_t from_1234[4] = {0x7098ADFFu, 0xB8AFC5ECu, 0xF718464Au, 0xF8A0832Du};
    static const uint32_t from_0[4] = {0x92CA2F0Fu, 0x3CD6E3F3u, 0x1B147DCCu, 0x4C081DBFu};
    DwiPool p;
    p.sensor_events = 9;
    dwi_pool_init(&p, 1234);
    assert_state(&p, from_1234);
    assert(p.sensor_events == 0);
    dwi_pool_init(&p, 0);
    assert_state(&p, from_0);
}

static void test_mix_known_answers(void) {
    static const MixCase cases[] = {
        {{0x7098ADFFu, 0xB8AFC5ECu, 0xF718464Au, 0xF8A0832Du},
         0x0000BEEFu,
         {0x309755D1u, 0x3F2F90B6u, 0xD80B8D5Au, 0x7A360A00u}},
        {{0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u},
         0x00000000u,
         {0x77777777u, 0x00000000u, 0x66666622u, 0x33333333u}},
        {{5, 0, 0, 0}, 5, {1, 1, 1, 0}},
        {{0, 0, 0, 0}, 0, {1, 1, 1, 0}},
        {{2, 0, 0, 0}, 0, {2, 2, 2, 0}},
        {{0, 2, 0, 0}, 0, {2, 2, 0x400u, 0x1000u}},
        {{0, 0, 2, 0}, 0, {0, 2, 2, 0}},
        {{0, 0, 0, 2}, 0, {2, 0, 0, 0x1000u}},
    };
    for(size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        DwiPool p = {{0}, 7};
        memcpy(p.s, cases[i].before, sizeof p.s);
        dwi_pool_mix(&p, cases[i].sample);
        assert_state(&p, cases[i].after);
        assert(p.sensor_events == 8);
    }
}

static void test_pick_known_answers(void) {
    /* The last two cases sit on the rejection threshold of n = 60000 (47296): the word just
     * below it is redrawn, the word on it is accepted. */
    static const PickCase cases[] = {
        {{0x7098ADFFu, 0xB8AFC5ECu, 0xF718464Au, 0xF8A0832Du},
         0,
         65535,
         45978,
         {0x3097EB3Eu, 0x3F2F2E59u, 0xD80B33B5u, 0x7A360A00u}},
        {{0xFCE78261u, 0xCD967207u, 0xA68F390Du, 0x9F87D7A3u},
         0x12345678u,
         1000,
         969,
         {0xBCC271BDu, 0x85CA9F13u, 0x64B8E314u, 0x8D2D2290u}},
        {{0x582531C1u, 0xBDE772CAu, 0xD2D8C67Au, 0x17193248u},
         0x0000FFFFu,
         7,
         4,
         {0xF2DB8EBCu, 0x371A7A8Eu, 0x44189C44u, 0xF2041557u}},
        {{5, 0, 0, 0}, 5, 65535, 5760, {0, 1, 0x200u, 0x800u}},
        {{0, 0, 0, 0}, 0, 65535, 5760, {0, 1, 0x200u, 0x800u}},
        {{2, 0, 0, 0}, 0, 65535, 11520, {0, 2, 0x400u, 0x1000u}},
        {{0, 2, 0, 0}, 0, 65535, 11520, {2, 2, 0x400u, 0x1000u}},
        {{0, 0, 2, 0}, 0, 65535, 11520, {2, 0, 0x402u, 0x1000u}},
        {{0, 0, 0, 2}, 0, 65535, 11520, {0x801000u, 0x1002u, 0x1400u, 0x1004u}},
        {{0x01234567u, 0x02CCCCD5u, 0x089ABCDEu, 0x03456789u},
         0,
         60000,
         45820,
         {0x46853B5Bu, 0x9BFF88EEu, 0x7AE06582u, 0x7EAB0231u}},
        {{0x01234567u, 0x4CE38E41u, 0x089ABCDEu, 0x03456789u},
         0,
         60000,
         47296,
         {0x4E85ACAFu, 0x455A77F8u, 0xCEA57BB9u, 0x374E427Du}},
    };
    for(size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        DwiPool p = {{0}, 0};
        memcpy(p.s, cases[i].before, sizeof p.s);
        assert(dwi_pool_pick(&p, cases[i].trng, cases[i].n) == cases[i].value);
        assert_state(&p, cases[i].after);
    }
}

static void assert_fresh_run(
    uint32_t pool_seed,
    uint32_t trng_seed,
    uint16_t n,
    uint8_t column,
    const uint16_t* expected,
    int count) {
    DwiPool p;
    DwiRecent r;
    dwi_pool_init(&p, pool_seed);
    dwi_recent_init(&r);
    fake_state = trng_seed;
    for(int i = 0; i < count; i++) {
        uint16_t v = dwi_pick_fresh(&p, &r, column, fake_trng, n);
        assert(v == expected[i]);
    }
    assert(r.len[column] == (count < DWI_RECENT ? count : DWI_RECENT));
    assert(r.head[column] == count % DWI_RECENT);
    for(int i = 1; i <= r.len[column]; i++) {
        assert(
            r.last[column][(r.head[column] + DWI_RECENT - i) % DWI_RECENT] == expected[count - i]);
    }
}

static void test_pick_fresh_known_sequences(void) {
    static const uint16_t wide[] = {14, 23, 3,  21, 37, 1,  0,  25, 10, 33,
                                    4,  5,  18, 19, 23, 11, 36, 31, 24, 27};
    static const uint16_t tiny[] = {1, 0, 2, 1, 0, 2, 1, 0, 2, 1, 0, 2};
    static const uint16_t zero_first[] = {0};
    assert_fresh_run(9, 42, 40, 1, wide, 20);
    assert_fresh_run(3, 7, 3, 0, tiny, 12);
    assert_fresh_run(4, 42, 40, 1, zero_first, 1);
}

static void test_pick_fresh_scans_on_when_retries_run_out(void) {
    static const uint16_t recent[DWI_RECENT] = {1, 2, 3, 4, 6, 7, 8, 9};
    DwiPool p = {{2721480102u, 747830097u, 4124291668u, 4045082163u}, 0};
    DwiRecent r;
    dwi_recent_init(&r);
    memcpy(r.last[1], recent, sizeof recent);
    r.len[1] = DWI_RECENT;
    fake_state = 454222839u;
    /* All 33 draws are recent, so the retries give up and the scan goes on from the last one (1)
     * to the free 5; drawing on until a free value turned up would give 0 instead. */
    uint16_t v = dwi_pick_fresh(&p, &r, 1, fake_trng, 10);
    assert(v == 5);
}

int main(void) {
    test_init_known_state();
    test_mix_known_answers();
    test_pick_known_answers();
    test_pick_fresh_known_sequences();
    test_pick_fresh_scans_on_when_retries_run_out();
    puts("test_dwi_entropy: ok");
    return 0;
}
