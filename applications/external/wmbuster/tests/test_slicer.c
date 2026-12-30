/* Host-side tests for src/radio/wmbus_slicer.c. Frames are synthetic
 * (counting bytes); no real meter data. */

#include "../src/radio/wmbus_slicer.h"
#include "../src/protocol/wmbus_crc.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, ...)         \
    do {                         \
        if(!(cond)) {            \
            printf("FAIL ");     \
            printf(__VA_ARGS__); \
            printf("\n");        \
            failures++;          \
        }                        \
    } while(0)

static WmbusSlicer s;

static size_t put_block(uint8_t* f, const uint8_t* d, size_t n) {
    memcpy(f, d, n);
    uint16_t c = wmbus_crc(d, n);
    f[n] = (uint8_t)(c >> 8);
    f[n + 1] = (uint8_t)c;
    return n + 2;
}

static void fill(uint8_t* raw, size_t L) {
    raw[0] = (uint8_t)L;
    for(size_t i = 1; i <= L; i++)
        raw[i] = (uint8_t)(i * 7 + 3);
}

/* Format A: `raw` gets the L + 1 bytes without CRCs. */
static size_t build_a(uint8_t* f, uint8_t* raw, size_t L) {
    fill(raw, L);
    size_t out = put_block(f, raw, 10);
    for(size_t at = 10; at < L + 1;) {
        size_t n = L + 1 - at > 16 ? 16 : L + 1 - at;
        out += put_block(f + out, raw + at, n);
        at += n;
    }
    return out;
}

/* Short Format B (one CRC): `raw` gets the frame without it. */
static size_t build_b(uint8_t* f, uint8_t* raw, size_t L) {
    fill(raw, L);
    size_t n = put_block(f, raw, L - 1);
    raw[0] = (uint8_t)(L - 2); /* L shrinks with the CRC that is removed */
    return n;
}

static void put_bits(uint8_t* out, size_t* bit, unsigned v, unsigned n) {
    while(n--) {
        if((v >> n) & 1u) out[*bit >> 3] |= (uint8_t)(0x80u >> (*bit & 7));
        (*bit)++;
    }
}

static size_t encode_3of6(uint8_t* out, const uint8_t* f, size_t n) {
    static const uint8_t code[16] = {
        0x16,
        0x0D,
        0x0E,
        0x0B,
        0x1C,
        0x19,
        0x1A,
        0x13,
        0x2C,
        0x25,
        0x26,
        0x23,
        0x34,
        0x31,
        0x32,
        0x29};
    size_t bit = 0;
    memset(out, 0, n * 2);
    for(size_t i = 0; i < n; i++) {
        put_bits(out, &bit, code[f[i] >> 4], 6);
        put_bits(out, &bit, code[f[i] & 15], 6);
    }
    return (bit + 7) / 8;
}

/* EN 13757-4 S-mode: 1 is sent as 01, 0 as 10. */
static size_t encode_manchester(uint8_t* out, const uint8_t* f, size_t n) {
    size_t bit = 0;
    memset(out, 0, n * 2);
    for(size_t i = 0; i < n * 8; i++)
        put_bits(out, &bit, ((f[i >> 3] >> (7 - (i & 7))) & 1u) ? 1 : 2, 2);
    return bit / 8;
}

/* Feed in chunks as the FIFO drain does; stops at the first result. */
static WmbusSliceResult feed(const uint8_t* p, size_t n, size_t chunk, size_t* used) {
    size_t at = 0;
    WmbusSliceResult r = WmbusSliceMore;
    while(at < n && r == WmbusSliceMore) {
        size_t k = n - at < chunk ? n - at : chunk;
        r = wmbus_slicer_push(&s, p + at, k);
        at += k;
    }
    if(used) *used = at;
    return r;
}

static void expect_frame(
    WmbusMode mode,
    const uint8_t* air,
    size_t n,
    const uint8_t* raw,
    size_t raw_len,
    const char* name) {
    static const size_t chunks[] = {1, 13, 63};
    for(size_t i = 0; i < 3; i++) {
        wmbus_slicer_init(&s, mode);
        WmbusSliceResult r = feed(air, n, chunks[i], NULL);
        CHECK(r == WmbusSliceFrame, "%s L=%u chunk %zu: result %d", name, raw[0], chunks[i], r);
        CHECK(
            s.payload_len == raw_len && !memcmp(s.payload, raw, raw_len),
            "%s L=%u chunk %zu: payload",
            name,
            raw[0],
            chunks[i]);
        CHECK(!wmbus_slicer_busy(&s), "%s: not reset after the frame", name);
    }
}

int main(void) {
    static uint8_t f[320], raw[320], air[700];

    /* Every length in every Format A mode. */
    for(size_t L = 9; L <= 255; L++) {
        size_t n = build_a(f, raw, L);
        size_t a = encode_manchester(air, f, n);
        expect_frame(WmbusModeS1, air, a, raw, L + 1, "S1");
        a = encode_3of6(air, f, n);
        expect_frame(WmbusModeT1, air, a, raw, L + 1, "T1");
        expect_frame(WmbusModeCT, air, a, raw, L + 1, "T1 in CT");
        air[0] = 0x54;
        air[1] = 0xCD;
        memcpy(air + 2, f, n);
        expect_frame(WmbusModeC1, air, n + 2, raw, L + 1, "C1 A");
        expect_frame(WmbusModeCT, air, n + 2, raw, L + 1, "C1 A in CT");
        expect_frame(WmbusModeCT, air + 1, n + 1, raw, L + 1, "C1 A from the format byte");
    }
    for(size_t L = 11; L <= 127; L++) {
        size_t n = build_b(f, raw, L);
        air[0] = 0x54;
        air[1] = 0x3D;
        memcpy(air + 2, f, n);
        expect_frame(WmbusModeC1, air, n + 2, raw, L - 1, "C1 B");
        expect_frame(WmbusModeCT, air, n + 2, raw, L - 1, "C1 B in CT");
    }
    printf("ok   every frame length in S1, T1, C1 and CT\n");

    /* Noise that claims a long frame is given up after the first block, so
     * RX can go back to sync search: 12 bytes are 18 chip bytes in T1. */
    size_t used;
    size_t n = build_a(f, raw, 200);
    f[5] ^= 0x10;
    size_t a = encode_3of6(air, f, n);
    wmbus_slicer_init(&s, WmbusModeT1);
    CHECK(feed(air, a, 1, &used) == WmbusSliceReject && used == 18, "T1 bad block 1: %zu", used);
    a = encode_manchester(air, f, n);
    wmbus_slicer_init(&s, WmbusModeS1);
    CHECK(feed(air, a, 1, &used) == WmbusSliceReject && used == 24, "S1 bad block 1: %zu", used);
    printf("ok   bad first block is rejected at once\n");

    /* An error in a later block still fails the frame. */
    n = build_a(f, raw, 40);
    f[20] ^= 0x01;
    a = encode_3of6(air, f, n);
    wmbus_slicer_init(&s, WmbusModeCT);
    CHECK(feed(air, a, 13, &used) == WmbusSliceReject, "bad later block");
    printf("ok   bad later block is rejected\n");

    /* Streams that can't be a frame. */
    static const uint8_t not_c[] = {0x54, 0x00}, no_c[] = {0x16}, short_l[] = {0x54, 0xCD, 0x03};
    wmbus_slicer_init(&s, WmbusModeCT);
    CHECK(feed(not_c, 2, 1, NULL) == WmbusSliceReject, "54 without a format byte");
    wmbus_slicer_init(&s, WmbusModeC1);
    CHECK(feed(no_c, 1, 1, NULL) == WmbusSliceReject, "not C-mode in C1");
    wmbus_slicer_init(&s, WmbusModeC1);
    CHECK(feed(short_l, 3, 1, NULL) == WmbusSliceReject, "L too short");
    printf("ok   impossible streams are rejected\n");

    /* A good frame right after a reject, without a new init. */
    n = build_a(f, raw, 30);
    a = encode_3of6(air, f, n);
    wmbus_slicer_init(&s, WmbusModeCT);
    feed(not_c, 2, 1, NULL);
    CHECK(
        feed(air, a, 13, NULL) == WmbusSliceFrame && s.payload_len == 31, "frame after a reject");
    printf("ok   frame after a reject\n");

    if(failures) {
        printf("%d slicer test(s) failed\n", failures);
        return 1;
    }
    printf("all slicer tests passed\n");
    return 0;
}
