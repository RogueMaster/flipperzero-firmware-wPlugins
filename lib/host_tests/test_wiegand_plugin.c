#include "munit.h"

#include "wiegand_logic.h"

#include <stdio.h>
#include <string.h>

static const uint8_t multi_match_bit_length = 37U;
static const uint64_t multi_match_bits = 0x1000100002ULL;

static MunitResult test_multi_match_count_and_descriptions(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    char description[64];
    munit_assert_size(seader_wiegand_match_count(multi_match_bit_length, multi_match_bits), ==, 2U);

    munit_assert_true(seader_wiegand_describe_match(
        multi_match_bit_length, multi_match_bits, 0U, description, sizeof(description)));
    munit_assert_string_equal(description, "H10302\nCN: 524289\n");

    munit_assert_true(seader_wiegand_describe_match(
        multi_match_bit_length, multi_match_bits, 1U, description, sizeof(description)));
    munit_assert_string_equal(description, "H10304\nFC: 1 CN: 1\n");

    return MUNIT_OK;
}

static MunitResult test_out_of_range_index_returns_empty_string(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    char description[64] = "stale";
    munit_assert_false(seader_wiegand_describe_match(
        multi_match_bit_length, multi_match_bits, 2U, description, sizeof(description)));
    munit_assert_string_equal(description, "");
    return MUNIT_OK;
}

static MunitResult test_h10301_vector_and_bounded_description(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    /* Facility 1, card 1, with valid leading-even and trailing-odd parity. */
    const uint64_t bits = 0x02020002ULL;
    char description[64];
    char short_description[8];

    munit_assert_size(seader_wiegand_match_count(26U, bits), ==, 1U);
    munit_assert_true(
        seader_wiegand_describe_match(26U, bits, 0U, description, sizeof(description)));
    munit_assert_string_equal(description, "H10301\nFC: 1 CN: 1\n");

    munit_assert_true(seader_wiegand_describe_match(
        26U, bits, 0U, short_description, sizeof(short_description)));
    munit_assert_string_equal(short_description, "H10301\n");

    return MUNIT_OK;
}

static MunitResult test_c1k35s_vector(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    char description[64];
    const uint64_t bits = 0x0000000600200003ULL;
    munit_assert_size(seader_wiegand_match_count(35U, bits), ==, 1U);
    munit_assert_true(
        seader_wiegand_describe_match(35U, bits, 0U, description, sizeof(description)));
    munit_assert_string_equal(description, "C1k35s\nFC: 1 CN: 1\n");
    return MUNIT_OK;
}

static MunitResult test_corrupt_parity_is_not_reported(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint64_t valid_26 = 0x02020002ULL;
    const uint64_t valid_35 = 0x0000000600200003ULL;
    const uint64_t valid_37 = 0x1000100002ULL;
    munit_assert_size(seader_wiegand_match_count(26U, valid_26 ^ (1ULL << 25U)), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(26U, valid_26 ^ 1ULL), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(35U, valid_35 ^ (1ULL << 34U)), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(35U, valid_35 ^ (1ULL << 33U)), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(35U, valid_35 ^ 1ULL), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(37U, valid_37 ^ (1ULL << 36U)), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(37U, valid_37 ^ 1ULL), ==, 0U);
    munit_assert_size(seader_wiegand_match_count(0U, 0U), ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_reused_description_buffer_stays_per_index(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    char description[64];
    char combined[128] = {0};
    const size_t count = seader_wiegand_match_count(multi_match_bit_length, multi_match_bits);

    for(size_t i = 0; i < count; i++) {
        if(seader_wiegand_describe_match(
               multi_match_bit_length, multi_match_bits, i, description, sizeof(description))) {
            size_t used = strlen(combined);
            snprintf(combined + used, sizeof(combined) - used, "%s\n", description);
        }
    }

    munit_assert_string_equal(
        combined,
        "H10302\nCN: 524289\n\nH10304\nFC: 1 CN: 1\n\n");
    return MUNIT_OK;
}

static MunitTest test_wiegand_plugin_cases[] = {
    {(char*)"/multi-match", test_multi_match_count_and_descriptions, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/h10301-vector", test_h10301_vector_and_bounded_description, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/c1k35s-vector", test_c1k35s_vector, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/corrupt-parity", test_corrupt_parity_is_not_reported, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/out-of-range", test_out_of_range_index_returns_empty_string, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/reused-buffer", test_reused_description_buffer_stays_per_index, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_wiegand_plugin_suite = {
    "/wiegand-plugin",
    test_wiegand_plugin_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
