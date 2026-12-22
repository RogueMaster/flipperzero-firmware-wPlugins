// Host test for decoding reader frames off MISO (see README for the build line). Each frame is
// Miller-encoded here from its bytes, as pause ends on the 64 MHz cycle counter.

#include "../scout_xtx_i.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

#define T0         (1000000U) // the SOF's pause ends here
#define PAUSE      (294U) // 4.6 us, a pause on MISO at a reader
#define PAUSE_END  (T0 - 205U * SCOUT_XTX_CYCLES_PER_US) // OTP 1's, before the SELECT
#define RISE_MAX   (128U)
#define FRAME_BITS (SCOUT_XTX_PAUSED_BYTES * 8U)

// A blind SELECT: 93 70, a UID, its BCC and CRC_A
static const uint8_t select_frame[] = {0x93, 0x70, 0xDE, 0xAD, 0xBE, 0xEF, 0x22, 0xB9, 0x9C};

// Each byte, the lowest bit first, then its odd parity
static size_t bits_of(uint8_t* bits, const uint8_t* bytes, size_t len) {
    size_t n = 0;
    for(size_t i = 0; i < len; i++) {
        for(size_t b = 0; b < 8U; b++) {
            bits[n++] = (bytes[i] >> b) & 1U;
        }
        bits[n++] = scout_xtx_odd_parity(bytes[i]);
    }
    return n;
}

// Miller: the SOF's Z, then X for a 1, Z for a 0 after a 0, none after a 1, and the EOF's 0.
// Pause ends land off the grid by +-jitter cycles in turn
static size_t miller(uint32_t* rise, const uint8_t* bits, size_t nbits, int32_t jitter) {
    size_t n = 0;
    rise[n++] = T0;
    bool prev_one = false;
    for(size_t k = 1; k <= nbits + 1U; k++) {
        const bool one = k <= nbits && bits[k - 1U];
        if(one || !prev_one) {
            const uint32_t half_bit = one ? 2U * k + 1U : 2U * k;
            const int32_t off = n % 2U ? jitter : -jitter;
            rise[n++] = T0 + (half_bit * SCOUT_XTX_HALF_BIT_X100 + 50U) / 100U + (uint32_t)off;
        }
        prev_one = one;
    }
    return n;
}

static size_t encode(uint32_t* rise, const uint8_t* bytes, size_t len, int32_t jitter) {
    uint8_t bits[FRAME_BITS];
    return miller(rise, bits, bits_of(bits, bytes, len), jitter);
}

static void test_select_decodes(void) {
    uint32_t rise[RISE_MAX];
    uint8_t data[2] = {0};
    // +-14 cycles: 3 fc
    size_t n = encode(rise, select_frame, sizeof(select_frame), 14);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 72U);
    CHECK(data[0] == 0x93 && data[1] == 0x70);
    n = encode(rise, select_frame, sizeof(select_frame), 60);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 72U);
    // Off the grid by more than a quarter half-bit
    n = encode(rise, select_frame, sizeof(select_frame), 90);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
    // One pause off, either way: each side of the grid's check
    n = encode(rise, select_frame, sizeof(select_frame), 0);
    rise[n / 2U] += 100U;
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
    rise[n / 2U] -= 200U;
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
}

// The +0 path's grid, at its 16 bytes: 7-bit frames have only Miller against noise
static void test_auth_frames(void) {
    uint32_t rise[RISE_MAX];
    uint8_t paused[16];
    int32_t mean = 0;
    const uint8_t reqa[] = {0, 1, 1, 0, 0, 1, 0};
    const uint8_t probe[] = {0, 0, 0, 0, 1, 0, 1};
    const uint8_t* const shorts[] = {reqa, probe};
    const uint8_t cmds[] = {0x26, 0x50};
    for(size_t i = 0; i < 2U; i++) {
        memset(paused, 0, sizeof(paused));
        const size_t n = miller(rise, shorts[i], 7U, 0);
        CHECK(scout_xtx_grid(paused, sizeof(paused), rise, n, &mean) == 7U);
        CHECK(scout_xtx_miller_ok(paused, sizeof(paused), 7U));
        CHECK(scout_xtx_byte(paused, 1U, 7U) == cmds[i]);
    }
    // A pause at the start of a 0 after a 1, where Miller puts none
    memset(paused, 0, sizeof(paused));
    size_t n = miller(rise, reqa, sizeof(reqa), 0);
    CHECK(scout_xtx_grid(paused, sizeof(paused), rise, n, &mean) == 7U);
    paused[1] |= 1U; // half-bit 8
    CHECK(!scout_xtx_miller_ok(paused, sizeof(paused), 7U));
    // AUTH-A 60 04 and its CRC_A: 36 bits
    const uint8_t auth[] = {0x60, 0x04, 0xD1, 0x3D};
    memset(paused, 0, sizeof(paused));
    n = encode(rise, auth, sizeof(auth), 14);
    CHECK(scout_xtx_grid(paused, sizeof(paused), rise, n, &mean) == 36U);
}

static void test_bad_frames(void) {
    uint32_t rise[RISE_MAX];
    uint8_t bits[FRAME_BITS];
    uint8_t data[2] = {0};
    // A parity bit wrong
    size_t nbits = bits_of(bits, select_frame, sizeof(select_frame));
    bits[8] ^= 1U;
    size_t n = miller(rise, bits, nbits, 0);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
    // 7 bits: no whole byte
    const uint8_t reqa[] = {0, 1, 1, 0, 0, 1, 0};
    n = miller(rise, reqa, sizeof(reqa), 0);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
    // A parity bit wrong past the bytes kept
    nbits = bits_of(bits, select_frame, sizeof(select_frame));
    bits[5U * 9U + 8U] ^= 1U;
    n = miller(rise, bits, nbits, 0);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
    // A pause after the EOF
    n = encode(rise, select_frame, sizeof(select_frame), 0);
    rise[n] = rise[n - 1U] + 2U * (SCOUT_XTX_HALF_BIT_X100 / 100U);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n + 1U) == 0U);
    // One inside it, where Miller puts none: bit 3 is a 0 after a 1, which has no pause. The
    // bits and parity still read the same
    n = encode(rise, select_frame, sizeof(select_frame), 0);
    for(size_t i = n; i > 3U; i--) {
        rise[i] = rise[i - 1U];
    }
    rise[3] = T0 + (6U * SCOUT_XTX_HALF_BIT_X100 + 50U) / 100U;
    CHECK(rise[2] < rise[3] && rise[3] < rise[4]);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n + 1U) == 0U);
    // 12 bytes run past the last half-bit kept
    const uint8_t longer[12] = {0x93, 0x70};
    n = encode(rise, longer, sizeof(longer), 0);
    CHECK(scout_xtx_decode_bytes(data, sizeof(data), rise, n) == 0U);
}

// The pause alone: its width; only the first counts
static void test_lone(void) {
    ScoutWatchResult watch = {.seen = ScoutWatchNone};
    const uint32_t fall = PAUSE_END - PAUSE;
    scout_xtx_lone(&watch, fall, PAUSE_END);
    CHECK(watch.seen == ScoutWatchPause && watch.width_x10 == 46U);
    // 0.5-8 us, each end
    const uint32_t widths[] = {31U, 32U, 511U, 512U, 20U};
    const uint8_t seen[] = {
        ScoutWatchStray, ScoutWatchPause, ScoutWatchPause, ScoutWatchStray, ScoutWatchStray};
    const uint8_t width_x10[] = {5U, 5U, 80U, 80U, 3U};
    for(size_t i = 0; i < sizeof(widths) / sizeof(widths[0]); i++) {
        watch = (ScoutWatchResult){.seen = ScoutWatchNone};
        scout_xtx_lone(&watch, fall, fall + widths[i]);
        CHECK(watch.seen == seen[i] && watch.width_x10 == width_x10[i]);
    }
}

static void test_watch_frame(void) {
    uint32_t rise[RISE_MAX];
    // The SELECT alone
    size_t n = encode(rise, select_frame, sizeof(select_frame), 14);
    ScoutWatchResult watch = {.seen = ScoutWatchNone};
    scout_xtx_watch_frame(&watch, rise, n, 0U);
    CHECK(watch.seen == ScoutWatchNone && watch.bits == 72U && watch.before_us == 0U);
    CHECK(watch.data[0] == 0x93 && watch.data[1] == 0x70);

    // After a pause alone already seen
    watch = (ScoutWatchResult){.seen = ScoutWatchPause, .width_x10 = 46};
    scout_xtx_watch_frame(&watch, rise, n, PAUSE_END);
    CHECK(watch.seen == ScoutWatchPause && watch.width_x10 == 46U && watch.bits == 72U);
    CHECK(watch.before_us == 205U);

    // The pause under 2.5 bits before the SOF: one burst with the frame
    uint32_t merged[RISE_MAX];
    merged[0] = T0 - 600U;
    for(size_t i = 0; i < n; i++) {
        merged[i + 1U] = rise[i];
    }
    watch = (ScoutWatchResult){.seen = ScoutWatchNone};
    scout_xtx_watch_frame(&watch, merged, n + 1U, 0U);
    CHECK(watch.seen == ScoutWatchNone && watch.bits == 0U);

    // Noise: no frame, and no pause made up from it
    const uint32_t noise[] = {T0, T0 + 1000U, T0 + 1111U, T0 + 2900U};
    watch = (ScoutWatchResult){.seen = ScoutWatchNone};
    scout_xtx_watch_frame(&watch, noise, 4U, 0U);
    CHECK(watch.seen == ScoutWatchNone && watch.bits == 0U);

    // Nothing came
    watch = (ScoutWatchResult){.seen = ScoutWatchNone};
    scout_xtx_watch_frame(&watch, rise, 0U, 0U);
    CHECK(watch.seen == ScoutWatchNone && watch.bits == 0U);
}

// Lost only with the field on: a field drop looks as broken, but hides no frame
static void test_watch_end(void) {
    const struct {
        ScoutWatchResult watch;
        bool broken;
        size_t n;
        bool field;
        uint8_t seen;
        bool lost;
    } cases[] = {
        {{.seen = ScoutWatchNone}, false, 0, true, ScoutWatchNone, false},
        {{.seen = ScoutWatchNone}, false, 0, false, ScoutWatchBroken, false},
        {{.seen = ScoutWatchNone}, false, 5, true, ScoutWatchNone, true},
        {{.seen = ScoutWatchNone}, false, 5, false, ScoutWatchBroken, false},
        {{.seen = ScoutWatchNone}, true, 0, true, ScoutWatchBroken, true},
        {{.seen = ScoutWatchNone}, true, 0, false, ScoutWatchBroken, false},
        {{.seen = ScoutWatchPause}, false, 0, true, ScoutWatchPause, false},
        {{.seen = ScoutWatchPause}, false, 0, false, ScoutWatchBroken, false},
        {{.seen = ScoutWatchNone, .bits = 72}, false, 40, true, ScoutWatchNone, false},
        {{.seen = ScoutWatchPause, .bits = 72}, false, 40, false, ScoutWatchPause, false},
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const ScoutWatchResult end =
            scout_xtx_watch_end(cases[i].watch, cases[i].broken, cases[i].n, cases[i].field);
        if(end.seen != cases[i].seen || end.lost != cases[i].lost) printf("  case %zu\n", i);
        CHECK(end.seen == cases[i].seen && end.lost == cases[i].lost);
    }
}

int main(void) {
    test_select_decodes();
    test_auth_frames();
    test_bad_frames();
    test_lone();
    test_watch_frame();
    test_watch_end();
    if(failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("all xtx tests passed\n");
    return 0;
}
