#include "munit.h"
#include "credential_sio_label.h"
#include "picopass_sio.h"

static MunitResult test_returns_false_without_sio(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    char label[16] = "unchanged";

    munit_assert_false(
        seader_sio_label_format(false, false, 0U, label, sizeof(label)));
    munit_assert_string_equal(label, "");
    return MUNIT_OK;
}

static MunitResult test_formats_generic_sio_for_desfire(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    char label[16] = {0};

    munit_assert_true(
        seader_sio_label_format(true, false, 0U, label, sizeof(label)));
    munit_assert_string_equal(label, "+SIO");
    return MUNIT_OK;
}

static MunitResult test_formats_sr_and_se_for_picopass(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    char label[16] = {0};

    munit_assert_true(
        seader_sio_label_format(true, true, 6U, label, sizeof(label)));
    munit_assert_string_equal(label, "+SIO(SE)");

    munit_assert_true(
        seader_sio_label_format(true, true, 10U, label, sizeof(label)));
    munit_assert_string_equal(label, "+SIO(SR)");
    return MUNIT_OK;
}

static MunitResult test_formats_unknown_picopass_layout(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    char label[16] = {0};

    munit_assert_true(
        seader_sio_label_format(true, true, 0U, label, sizeof(label)));
    munit_assert_string_equal(label, "+SIO(?)");
    return MUNIT_OK;
}

static MunitResult test_assembles_live_dual_credential_sio(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    static const uint8_t block10[32] = {
        0x30, 0x33, 0x81, 0x06, 0x01, 0x84, 0xDE, 0x38,
        0x83, 0x5B, 0xA5, 0x02, 0x05, 0x00, 0xA6, 0x08,
        0x81, 0x01, 0x01, 0x04, 0x03, 0x03, 0x00, 0x08,
        0xA7, 0x17, 0x85, 0x15, 0x06, 0x8F, 0xAA, 0xF4,
    };
    static const uint8_t block13[32] = {
        0xA7, 0x17, 0x85, 0x15, 0x06, 0x8F, 0xAA, 0xF4,
        0xE9, 0x8C, 0x29, 0x39, 0xD2, 0xF6, 0x4A, 0xBD,
        0x94, 0x10, 0x6D, 0xD5, 0x4D, 0x62, 0x20, 0xD4,
        0xFF, 0xA9, 0x02, 0x05, 0x00, 0x05, 0x00, 0x00,
    };
    uint8_t sio[128] = {0};
    size_t sio_len = 0U;
    uint8_t start_block = 0U;
    static const uint8_t unrelated[] = {0xA3, 0x03, 0x03, 0x03};

    munit_assert_false(seader_picopass_sio_append(
        sio, sizeof(sio), &sio_len, &start_block, 6U, unrelated, sizeof(unrelated)));
    munit_assert_size(sio_len, ==, 0U);
    munit_assert_true(seader_picopass_sio_append(
        sio, sizeof(sio), &sio_len, &start_block, 10U, block10, sizeof(block10)));
    munit_assert_true(seader_picopass_sio_append(
        sio, sizeof(sio), &sio_len, &start_block, 13U, block13, sizeof(block13)));
    munit_assert_uint8(start_block, ==, 10U);
    munit_assert_size(sio_len, ==, 56U);
    munit_assert_memory_equal(24U, sio, block10);
    munit_assert_memory_equal(sizeof(block13), sio + 24U, block13);
    munit_assert_false(seader_picopass_sio_append(
        sio, sizeof(sio), &sio_len, &start_block, 9U, block13, sizeof(block13)));
    munit_assert_size(sio_len, ==, 56U);
    munit_assert_false(seader_picopass_sio_append(
        sio, sizeof(sio), &sio_len, &start_block, 30U, block13, sizeof(block13)));
    munit_assert_size(sio_len, ==, 56U);
    return MUNIT_OK;
}

static MunitTest test_credential_sio_label_cases[] = {
    {(char*)"/no-sio", test_returns_false_without_sio, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/desfire-generic", test_formats_generic_sio_for_desfire, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/picopass-sr-se", test_formats_sr_and_se_for_picopass, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/picopass-unknown", test_formats_unknown_picopass_layout, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/live-dual-credential-sio", test_assembles_live_dual_credential_sio, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_credential_sio_label_suite = {
    "",
    test_credential_sio_label_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
