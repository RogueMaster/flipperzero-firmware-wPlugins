#include "../src/drivers/engine/driver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const WmbusDriver wmbus_drv_apator_hca;
extern const WmbusDriver wmbus_drv_apator_eitn40;

const WmbusDriver* const wmbus_engine_registry[] = {
    &wmbus_drv_apator_hca,
    &wmbus_drv_apator_eitn40};
const size_t wmbus_engine_registry_len = 2;

#define MANUF(a, b, c)                                                             \
    ((uint16_t)((((uint16_t)((a) - '@')) << 10) | (((uint16_t)((b) - '@')) << 5) | \
                ((uint16_t)((c) - '@'))))

static int expect_contains(const char* name, const char* out, const char* expected) {
    if(strstr(out, expected)) return 0;
    fprintf(stderr, "%s: missing '%s' in:\n%s\n", name, expected, out);
    return 1;
}

static void decode(const uint8_t* apdu, size_t len, char* out, size_t cap) {
    wmbus_engine_decode(MANUF('A', 'P', 'A'), 0x04, 0x08, apdu, len, out, cap);
}

/* wmbusmeters apatoreitn.xmq test HCA1: bare 15-byte frame after
 * CI=0xA0. Expected: current 1, previous 89, date 2022-09-18,
 * season start 2016-05-01, seal broken 2019-08-28,
 * temp prev 19.890625, temp avg 21.703125. */
static int run_upstream_direct(void) {
    const uint8_t apdu[] = {
        0xA1,
        0x00,
        0x00,
        0x59,
        0x00,
        0x1C,
        0x27,
        0x01,
        0x00,
        0x32,
        0x2D,
        0xE4,
        0x13,
        0xB4,
        0x15,
    };
    char out[256];
    int fails = 0;

    decode(apdu, sizeof(apdu), out, sizeof(out));

    fails += expect_contains("direct", out, "Apator HCA\n");
    fails += expect_contains("direct", out, "Current 1\n");
    fails += expect_contains("direct", out, "Previous 89\n");
    fails += expect_contains("direct", out, "Date 2022-09-18\n");
    fails += expect_contains("direct", out, "Season 2016-05-01\n");
    fails += expect_contains("direct", out, "Seal BROKEN\n");
    fails += expect_contains("direct", out, "ESBDate 2019-08-28\n");
    fails += expect_contains("direct", out, "TempPrev 19.891 C\n");
    fails += expect_contains("direct", out, "TempAvg 21.703 C\n");

    return fails;
}

/* Same frame wrapped in a leading 0xA0 marker (upstream
 * frame_direct_with_a0 variant). */
static int run_upstream_a0_prefixed(void) {
    const uint8_t apdu[] = {
        0xA0,
        0xA1,
        0x00,
        0x00,
        0x59,
        0x00,
        0x1C,
        0x27,
        0x01,
        0x00,
        0x32,
        0x2D,
        0xE4,
        0x13,
        0xB4,
        0x15,
    };
    char out[256];
    int fails = 0;

    decode(apdu, sizeof(apdu), out, sizeof(out));

    fails += expect_contains("a0", out, "Current 1\n");
    fails += expect_contains("a0", out, "Previous 89\n");
    fails += expect_contains("a0", out, "Date 2022-09-18\n");

    return fails;
}

/* wmbusmeters apatoreitn.xmq test HCA2: CI=0xB6 wrapper — skip
 * count 0x0A, ten bytes, 0xA0 marker, then the direct frame.
 * Expected: current 0, previous 2424, date 2022-08-31, season
 * start 2016-05-01, seal OK (esb null), temp prev 22.390625,
 * temp avg 25.78125. */
static int run_upstream_b6(void) {
    const uint8_t apdu[] = {
        0x0A, 0xFF, 0xFF, 0xF5, 0x45, 0x01, 0x86, 0xF4, 0x1B, 0x9D, 0x58, 0xA0, 0xA1, 0x00,
        0x00, 0x78, 0x09, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x2D, 0x64, 0x16, 0xC8, 0x19,
    };
    char out[256];
    int fails = 0;

    decode(apdu, sizeof(apdu), out, sizeof(out));

    fails += expect_contains("b6", out, "Current 0\n");
    fails += expect_contains("b6", out, "Previous 2424\n");
    fails += expect_contains("b6", out, "Date 2022-08-31\n");
    fails += expect_contains("b6", out, "Season 2016-05-01\n");
    fails += expect_contains("b6", out, "Seal OK\n");
    fails += expect_contains("b6", out, "TempPrev 22.391 C\n");
    fails += expect_contains("b6", out, "TempAvg 25.781 C\n");

    return fails;
}

/* Field-verified live capture (APDU only, no meter ID): verified
 * against wmbusmeters 3.0.0 analyze and the on-meter display
 * (display shows TempPrev). Season lo 0x21 -> 2016-01-01. */
static int run_live_sample(void) {
    const uint8_t apdu[] = {
        0x21,
        0x01,
        0x00,
        0xD5,
        0x19,
        0x00,
        0x00,
        0xD8,
        0x28,
        0xE8,
        0x34,
        0x94,
        0x15,
        0x98,
        0x16,
    };
    char out[256];
    int fails = 0;

    decode(apdu, sizeof(apdu), out, sizeof(out));

    fails += expect_contains("live", out, "Current 10456\n");
    fails += expect_contains("live", out, "Previous 6613\n");
    fails += expect_contains("live", out, "Date 2026-07-08\n");
    fails += expect_contains("live", out, "Season 2016-01-01\n");
    fails += expect_contains("live", out, "Seal OK\n");
    fails += expect_contains("live", out, "TempPrev 21.578 C\n");
    fails += expect_contains("live", out, "TempAvg 22.594 C\n");

    return fails;
}

static int run_bad_length(void) {
    const uint8_t apdu[] = {0x21, 0x01, 0x00};
    char out[256];
    int fails = 0;

    decode(apdu, sizeof(apdu), out, sizeof(out));

    fails += expect_contains("bad_length", out, "Apator HCA\n");
    fails += expect_contains("bad_length", out, "Bytes 3\n");
    fails += expect_contains("bad_length", out, "Status bad length\n");
    fails += expect_contains("bad_length", out, "Hex00 210100\n");

    return fails;
}

/* wmbusmeters apatoreitn40.xmq tests HCA1..HCA3: the APDU after CI=0xA0 of
 * the three public telegrams (versions 0x09, 0x0D, 0x09). */
static const uint8_t k_eitn_hca1[54] = {
    0x00, 0x00, 0xA1, 0x00, 0x81, 0x01, 0x6B, 0x01, 0x3F, 0x00, 0xA2, 0x00, 0x4E, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x18, 0x00, 0x1E, 0x00, 0x07, 0x00, 0x78, 0x00, 0x10, 0x00, 0x02, 0x00, 0x2F, 0x01,
    0xC7, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2D, 0x30, 0x06, 0x00, 0x00, 0x00,
};

static const uint8_t k_eitn_hca2[54] = {
    0x00, 0x00, 0x81, 0x00, 0x00, 0x00, 0xF9, 0x00, 0x07, 0x00, 0x10, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x17, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA8, 0x32, 0x04, 0x00, 0x00, 0x00,
};

static const uint8_t k_eitn_hca3[54] = {
    0x00, 0x00, 0xA1, 0x00, 0x00, 0x00, 0x6D, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1A, 0x00, 0x2F, 0x00, 0x0E, 0x00,
    0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x5D, 0x00, 0x3F, 0x01, 0xC7, 0x00, 0x2C, 0x33, 0x05, 0x00, 0x00, 0x00,
};

static int expect_text(const char* name, const char* out, const char* expected) {
    if(!strcmp(out, expected)) return 0;
    fprintf(stderr, "%s: expected:\n%sgot:\n%s\n", name, expected, out);
    return 1;
}

static void decode_eitn(
    uint8_t version,
    uint8_t ci,
    const uint8_t* apdu,
    size_t len,
    char* out,
    size_t cap) {
    const WmbusDecodeCtx ctx = {
        .manuf = MANUF('A', 'P', 'A'),
        .version = version,
        .medium = 0x08,
        .ci = ci,
        .apdu = apdu,
        .apdu_len = len,
    };
    wmbus_engine_decode_ctx(&ctx, out, cap);
}

/* Values as in upstream's expected JSON; temperatures rounded to 0.01. */
static int run_eitn40_upstream(void) {
    char out[512];
    int fails = 0;

    decode_eitn(0x09, 0xA0, k_eitn_hca1, sizeof(k_eitn_hca1), out, sizeof(out));
    fails += expect_text(
        "hca1",
        out,
        "Apator E-ITN 40\nCurrent 303\nPrevious 199\nDate 2024-01-13\n"
        "Seal OK\nMonth 63\nRad 24.06 C\nRoom 22.69 C\n2-3yAgo 0/0\n"
        "Season 05-01\nM1-3 162/78/0\nM4-6 0/0/0\nM7-9 0/0/0\n"
        "M10-12 24/30/7\nM13-15 120/16/2\n");

    decode_eitn(0x0D, 0xA0, k_eitn_hca2, sizeof(k_eitn_hca2), out, sizeof(out));
    fails += expect_text(
        "hca2",
        out,
        "Apator E-ITN 40\nCurrent 23\nPrevious 0\nDate 2025-05-08\n"
        "Seal OK\nMonth 7\nRad 0.00 C\nRoom 15.56 C\n2-3yAgo 0/0\n"
        "Season 04-01\nM1-3 16/0/0\nM4-6 0/0/0\nM7-9 0/0/0\n"
        "M10-12 0/0/0\nM13-15 0/0/0\n");

    decode_eitn(0x09, 0xA0, k_eitn_hca3, sizeof(k_eitn_hca3), out, sizeof(out));
    fails += expect_text(
        "hca3",
        out,
        "Apator E-ITN 40\nCurrent 0\nPrevious 93\nDate 2025-09-12\n"
        "Seal OK\nMonth 0\nRad 0.00 C\nRoom 22.81 C\n2-3yAgo 319/199\n"
        "Season 05-01\nM1-3 0/0/0\nM4-6 0/0/0\nM7-9 26/47/14\n"
        "M10-12 6/0/0\nM13-15 0/0/0\n");
    return fails;
}

/* Synthetic: HCA1 in the two wrappings of upstream's grammar, with a broken
 * seal, an unnamed status value and a temperature below zero. */
static int run_eitn40_variants(void) {
    uint8_t a[2 + 2 + 54] = {0x02, 0x11, 0x22, 0xA0};
    char out[512];
    int fails = 0;

    memcpy(a + 4, k_eitn_hca1, 54);
    decode_eitn(0x0D, 0xB6, a, 58, out, sizeof(out));
    fails += expect_contains("eitn b6", out, "Current 303\n");
    decode_eitn(0x0D, 0xA0, a + 3, 55, out, sizeof(out));
    fails += expect_contains("eitn a0", out, "Current 303\n");

    a[4 + 52] = a[4 + 53] = 0xFF;
    a[4 + 4] = 0xF8; /* -8 = -0.5 C */
    a[4 + 5] = 0xFF;
    decode_eitn(0x09, 0xA0, a + 4, 54, out, sizeof(out));
    fails += expect_contains("eitn seal", out, "Seal BROKEN\n");
    fails += expect_contains("eitn cold", out, "Rad -0.50 C\n");

    a[4 + 52] = 0x10;
    a[4 + 53] = 0x00;
    decode_eitn(0x09, 0xA0, a + 4, 54, out, sizeof(out));
    fails += expect_contains("eitn status", out, "Status 0x0010\n");

    /* The worst case: every number 65535. A short buffer stays terminated. */
    memset(a + 4, 0xFF, 54);
    a[4 + 48] = 0x2D; /* a valid date */
    a[4 + 49] = 0x30;
    decode_eitn(0x09, 0xA0, a + 4, 54, out, sizeof(out));
    fails += expect_contains("eitn max", out, "M13-15 65535/65535/65535\n");
    for(size_t cap = 1; cap < 260; cap++) {
        char* small = malloc(cap);
        decode_eitn(0x09, 0xA0, a + 4, 54, small, cap);
        if(strlen(small) >= cap) fails++;
        free(small);
    }
    return fails;
}

static int expect_no_reading(
    const char* name,
    uint8_t version,
    uint8_t ci,
    const uint8_t* apdu,
    size_t len) {
    char out[512];
    decode_eitn(version, ci, apdu, len, out, sizeof(out));
    if(strstr(out, "Status  no decoder\n") && !strstr(out, "Current") && !strstr(out, "Date"))
        return 0;
    fprintf(stderr, "%s v%02X len %u: readings in:\n%s\n", name, version, (unsigned)len, out);
    return 1;
}

static int run_eitn40_rejected(void) {
    int fails = 0;

    /* Truncated at every length; exact-size copies so ASan sees an overread. */
    for(size_t len = 0; len < 54; len++) {
        uint8_t* cut = malloc(len ? len : 1);
        memcpy(cut, k_eitn_hca1, len);
        fails += expect_no_reading("cut", 0x09, 0xA0, cut, len);
        free(cut);
    }
    uint8_t a[58] = {0};
    memcpy(a, k_eitn_hca1, 54);
    fails += expect_no_reading("long", 0x09, 0xA0, a, 55);
    fails += expect_no_reading("oms ci", 0x09, 0x7A, a, 54);
    a[48] = a[49] = 0; /* no date */
    fails += expect_no_reading("date", 0x09, 0xA0, a, 54);

    /* Wrapper lengths that do not add up. */
    const uint8_t b6[] = {0x0F, 0xA0};
    fails += expect_no_reading("b6", 0x09, 0xB6, b6, sizeof(b6));

    /* AES firmware: nothing, even if the bytes look like the clear layout. */
    fails += expect_no_reading("aes", 0x0A, 0xA0, k_eitn_hca1, 54);
    fails += expect_no_reading("aes", 0x0E, 0xA0, k_eitn_hca1, 54);
    return fails;
}

int main(void) {
    int fails = 0;

    fails += run_upstream_direct();
    fails += run_upstream_a0_prefixed();
    fails += run_upstream_b6();
    fails += run_live_sample();
    fails += run_bad_length();
    fails += run_eitn40_upstream();
    fails += run_eitn40_variants();
    fails += run_eitn40_rejected();

    if(fails) return 1;
    printf("All Apator HCA tests passed.\n");
    return 0;
}
