#include "munit.h"

#include "lib/loclass/optimized_cipher.h"
#include "lib/loclass/optimized_elite.h"
#include "lib/loclass/optimized_cipherutils.h"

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

static MunitResult test_elite_key_permutation(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t standard[8] = {0x6C, 0x8D, 0x44, 0xF9, 0x2A, 0x2D, 0x01, 0xBF};
    const uint8_t expected[8] = {0x8A, 0x0D, 0xB9, 0x88, 0xBB, 0xA7, 0x90, 0xEA};
    uint8_t permuted[8] = {0};
    uint8_t restored[8] = {0};
    loclass_permutekey(standard, permuted);
    loclass_permutekey_rev(permuted, restored);
    munit_assert_memory_equal(sizeof(expected), permuted, expected);
    munit_assert_memory_equal(sizeof(standard), restored, standard);
    return MUNIT_OK;
}

static MunitResult test_elite_hash2_key_table(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t key[8] = {0x5B, 0x7C, 0x62, 0xC4, 0x91, 0xC1, 0x1B, 0x39};
    const uint8_t expected[128] = {
        0xF1, 0x35, 0x59, 0xA1, 0x0D, 0x5A, 0x26, 0x7F, 0x18, 0x60, 0x0B, 0x96, 0x8A, 0xC0, 0x25, 0xC1,
        0xBF, 0xA1, 0x3B, 0xB0, 0xFF, 0x85, 0x28, 0x75, 0xF2, 0x1F, 0xC6, 0x8F, 0x0E, 0x74, 0x8F, 0x21,
        0x14, 0x7A, 0x55, 0x16, 0xC8, 0xA9, 0x7D, 0xB3, 0x13, 0x0C, 0x5D, 0xC9, 0x31, 0x8D, 0xA9, 0xB2,
        0xA3, 0x56, 0x83, 0x0F, 0x55, 0x7E, 0xDE, 0x45, 0x71, 0x21, 0xD2, 0x6D, 0xC1, 0x57, 0x1C, 0x9C,
        0x78, 0x2F, 0x64, 0x51, 0x42, 0x7B, 0x64, 0x30, 0xFA, 0x26, 0x51, 0x76, 0xD3, 0xE0, 0xFB, 0xB6,
        0x31, 0x9F, 0xBF, 0x2F, 0x7E, 0x4F, 0x94, 0xB4, 0xBD, 0x4F, 0x75, 0x91, 0xE3, 0x1B, 0xEB, 0x42,
        0x3F, 0x88, 0x6F, 0xB8, 0x6C, 0x2C, 0x93, 0x0D, 0x69, 0x2C, 0xD5, 0x20, 0x3C, 0xC1, 0x61, 0x95,
        0x43, 0x08, 0xA0, 0x2F, 0xFE, 0xB3, 0x26, 0xD7, 0x98, 0x0B, 0x34, 0x7B, 0x47, 0x70, 0xA0, 0xAB,
    };
    uint8_t actual[128] = {0};
    loclass_hash2(key, actual);
    munit_assert_memory_equal(sizeof(expected), actual, expected);
    loclass_hash2(key, NULL);
    return MUNIT_OK;
}

static MunitResult test_elite_hash1_is_bounded(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t csn[8] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    uint8_t indices[8] = {0};
    loclass_hash1(csn, indices);
    for(size_t i = 0U; i < sizeof(indices); i++) munit_assert_uint8(indices[i], <, 0x80U);
    return MUNIT_OK;
}

static MunitResult test_split_mac_apis_match_complete_apis(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t key[8] = {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9};
    uint8_t challenge[12] = {
        0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00};
    const uint8_t expected_reader[4] = {0x1D, 0x49, 0xC9, 0xDA};
    const uint8_t expected_card[4] = {0x5A, 0xA2, 0xAF, 0x92};
    uint8_t reader[4] = {0};
    uint8_t card[4] = {0};

    const LoclassState_t state = loclass_opt_doTagMAC_1(challenge, key);
    loclass_opt_doReaderMAC_2(state, challenge + 8U, reader, key);
    loclass_opt_doTagMAC_2(state, challenge + 8U, card, key);
    munit_assert_memory_equal(sizeof(reader), reader, expected_reader);
    munit_assert_memory_equal(sizeof(card), card, expected_card);

    memset(reader, 0, sizeof(reader));
    memset(card, 0, sizeof(card));
    loclass_opt_doBothMAC_2(state, challenge + 8U, reader, card, key);
    munit_assert_memory_equal(sizeof(reader), reader, expected_reader);
    munit_assert_memory_equal(sizeof(card), card, expected_card);
    memset(reader, 0, sizeof(reader));
    loclass_doMAC_N(challenge, sizeof(challenge), key, reader);
    munit_assert_memory_equal(sizeof(reader), reader, expected_reader);
    return MUNIT_OK;
}

static MunitResult test_elite_diversification_vector(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t csn[8] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    const uint8_t key[8] = {0x5B, 0x7C, 0x62, 0xC4, 0x91, 0xC1, 0x1B, 0x39};
    const uint8_t expected[8] = {0x40, 0x70, 0xCC, 0x51, 0x35, 0xE2, 0xC9, 0x5F};
    uint8_t actual[8] = {0};
    loclass_iclass_calc_div_key(csn, key, actual, true);
    munit_assert_memory_equal(sizeof(expected), actual, expected);
    return MUNIT_OK;
}

static MunitResult test_cipher_bit_and_byte_utilities(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t input[] = {0xA5U, 0x3CU};
    LoclassBitstreamIn_t head = {.buffer = input, .numbits = 16U, .position = 0U};
    munit_assert_true(loclass_headBit(&head));
    munit_assert_false(loclass_headBit(&head));
    munit_assert_int(loclass_bitsLeft(&head), ==, 14);
    LoclassBitstreamIn_t tail = {.buffer = input, .numbits = 16U, .position = 0U};
    munit_assert_false(loclass_tailBit(&tail));
    munit_assert_false(loclass_tailBit(&tail));

    uint8_t output[2] = {0};
    LoclassBitstreamOut_t out = {.buffer = output, .numbits = 16U, .position = 0U};
    loclass_pushBit(&out, true);
    loclass_push6bits(&out, 0x12U);
    munit_assert_uint8(output[0], ==, 0xA4U);

    uint8_t bytes[8] = {0};
    loclass_x_num_to_bytes(0x0123456789ABCDEFULL, sizeof(bytes), bytes);
    munit_assert_uint64(loclass_x_bytes_to_num(bytes, sizeof(bytes)), ==, 0x0123456789ABCDEFULL);
    munit_assert_uint8(loclass_reversebytes(0x96U), ==, 0x69U);
    uint8_t reversed[] = {0x01U, 0x02U, 0x04U};
    uint8_t copied[3] = {0};
    loclass_reverse_arraycopy(reversed, copied, sizeof(copied));
    loclass_reverse_arraybytes(reversed, sizeof(reversed));
    munit_assert_memory_equal(sizeof(reversed), reversed, copied);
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
    {"/elite-key-permutation", test_elite_key_permutation, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/elite-hash2-key-table", test_elite_hash2_key_table, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/elite-hash1-bounded", test_elite_hash1_is_bounded, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/split-mac-apis", test_split_mac_apis_match_complete_apis, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/elite-diversification", test_elite_diversification_vector, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/cipher-utilities", test_cipher_bit_and_byte_utilities, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_iclass_crypto_suite = {
    "/iclass-crypto", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
