/* Host-side tests for the Format B CRC handling in src/protocol/wmbus_crc.c.
 * Frames are synthetic (counting bytes); no real meter data. */

#include "../src/protocol/wmbus_crc.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, name)              \
    do {                               \
        if(!(cond)) {                  \
            printf("FAIL %s\n", name); \
            failures++;                \
        }                              \
    } while(0)

static void put_crc(uint8_t* p, size_t n) {
    uint16_t c = wmbus_crc(p, n);
    p[n] = (uint8_t)(c >> 8);
    p[n + 1] = (uint8_t)c;
}

/* Build a Format B frame with L = `L`. Returns total length (L + 1). */
static size_t build_b(uint8_t* f, size_t L, uint8_t* data_out /* stripped, may be NULL */) {
    size_t total = L + 1;
    bool split = L > 128;
    size_t data = total - (split ? 4 : 2);
    uint8_t raw[300];
    raw[0] = (uint8_t)L;
    for(size_t i = 1; i < data; i++)
        raw[i] = (uint8_t)(i * 7 + 3);
    if(data_out) {
        memcpy(data_out, raw, data);
        data_out[0] = (uint8_t)(data - 1);
    }
    if(split) {
        memcpy(f, raw, 126);
        put_crc(f, 126);
        memcpy(&f[128], &raw[126], data - 126);
        put_crc(&f[128], data - 126);
    } else {
        memcpy(f, raw, data);
        put_crc(f, data);
    }
    return total;
}

static void test_short(void) {
    uint8_t f[300], exp[300], out[300];
    size_t n, ol = 0;
    for(size_t L = 20; L <= 128; L += (L < 120 ? 50 : 4)) {
        n = build_b(f, L, exp);
        CHECK(wmbus_crc_verify_format_b(f, n), "short verify");
        CHECK(wmbus_crc_strip_format_b(f, n, out, sizeof(out), &ol), "short strip");
        CHECK(ol == L - 1 && out[0] == ol - 1, "short length matches L");
        CHECK(memcmp(out + 1, exp + 1, ol - 1) == 0, "short data");
    }
    n = build_b(f, 127, exp);
    CHECK(wmbus_crc_verify_format_b(f, n), "L=127");
}

static void test_long(void) {
    uint8_t f[300], exp[300], out[300];
    size_t ol = 0;
    size_t Ls[] = {129, 130, 140, 200, 250};
    for(size_t k = 0; k < sizeof(Ls) / sizeof(Ls[0]); k++) {
        size_t n = build_b(f, Ls[k], exp);
        CHECK(wmbus_crc_verify_format_b(f, n), "long verify");
        CHECK(wmbus_crc_strip_format_b(f, n, out, sizeof(out), &ol), "long strip");
        CHECK(ol == Ls[k] - 3, "long out_len");
        CHECK(out[0] == ol - 1, "long out L agrees with length");
        CHECK(memcmp(out, exp, ol) == 0, "long contiguous data");
    }
}

static void test_bad(void) {
    uint8_t f[300], out[300];
    size_t ol = 0;
    size_t n = build_b(f, 200, NULL);

    f[127] ^= 1; /* middle CRC */
    CHECK(!wmbus_crc_verify_format_b(f, n), "bad middle verify");
    CHECK(!wmbus_crc_strip_format_b(f, n, out, sizeof(out), &ol), "bad middle strip");
    f[127] ^= 1;

    f[n - 1] ^= 1; /* final CRC */
    CHECK(!wmbus_crc_verify_format_b(f, n), "bad final verify");
    CHECK(!wmbus_crc_strip_format_b(f, n, out, sizeof(out), &ol), "bad final strip");
    f[n - 1] ^= 1;

    f[50] ^= 1; /* data in block 1+2 */
    CHECK(!wmbus_crc_verify_format_b(f, n), "bad data");
    f[50] ^= 1;

    CHECK(wmbus_crc_verify_format_b(f, n), "restored ok");
    CHECK(!wmbus_crc_verify_format_b(f, n - 1), "truncated long");
    CHECK(!wmbus_crc_verify_format_b(f, 127), "truncated at middle");
    CHECK(!wmbus_crc_strip_format_b(f, n - 1, out, sizeof(out), &ol), "truncated long strip");
    CHECK(!wmbus_crc_strip_format_b(f, n, out, 100, &ol), "output too small");

    n = build_b(f, 60, NULL);
    CHECK(!wmbus_crc_verify_format_b(f, n - 1), "truncated short");
    CHECK(!wmbus_crc_verify_format_b(f, 2), "tiny");
    CHECK(!wmbus_crc_verify_format_b(f, 0), "empty");
    f[n - 2] ^= 1;
    CHECK(!wmbus_crc_verify_format_b(f, n), "bad short crc");
}

int main(void) {
    test_short();
    test_long();
    test_bad();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("test_crc: ok\n");
    return 0;
}
