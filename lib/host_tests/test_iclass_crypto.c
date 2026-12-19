#include "munit.h"

#include "lib/loclass/optimized_cipher.h"

#include <string.h>

typedef struct {
    uint8_t csn[8];
    uint8_t key[8];
    uint8_t diversified[8];
} DiversificationVector;

static MunitResult test_diversification_vectors(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    static const DiversificationVector vectors[] = {
        {{0x47, 0x47, 0x6C, 0x00, 0xF7, 0xFF, 0x12, 0xE0},
         {0xAE, 0xA6, 0x84, 0xA6, 0xDA, 0xB2, 0x32, 0x78},
         {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9}},
        {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
         {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
         {0x50, 0xE0, 0xD6, 0x60, 0x03, 0xAF, 0x41, 0xD3}},
        {{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF},
         {0xAE, 0xA6, 0x84, 0xA6, 0xDA, 0xB2, 0x32, 0x78},
         {0x04, 0xA2, 0x1F, 0x82, 0x96, 0x37, 0x9F, 0x35}},
        {{0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x00, 0x00, 0x00},
         {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77},
         {0x53, 0xA0, 0x0F, 0x4F, 0x18, 0xA9, 0x66, 0x0A}},
    };

    for(size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); i++) {
        uint8_t actual[8] = {0};
        loclass_iclass_calc_div_key(vectors[i].csn, vectors[i].key, actual, false);
        munit_assert_memory_equal(sizeof(actual), actual, vectors[i].diversified);
    }
    return MUNIT_OK;
}

static MunitResult test_authentication_mac_vectors(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t key[8] = {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9};
    uint8_t challenge[12] = {
        0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00};
    const uint8_t expected_reader[4] = {0x1D, 0x49, 0xC9, 0xDA};
    const uint8_t expected_card[4] = {0x5A, 0xA2, 0xAF, 0x92};
    uint8_t reader_mac[4] = {0};
    uint8_t card_mac[4] = {0};

    loclass_opt_doReaderMAC(challenge, key, reader_mac);
    loclass_opt_doTagMAC(challenge, key, card_mac);

    munit_assert_memory_equal(sizeof(reader_mac), reader_mac, expected_reader);
    munit_assert_memory_equal(sizeof(card_mac), card_mac, expected_card);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/diversification-vectors",
     test_diversification_vectors,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {"/authentication-mac-vectors",
     test_authentication_mac_vectors,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_iclass_crypto_suite = {
    "/iclass-crypto", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
