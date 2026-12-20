#include "munit.h"
#include "pacs_bits.h"

static MunitResult test_live_picopass_and_seos_pacs(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    /* PACS BIT STRING contents from the final SAM responses in the captured sessions. */
    static const uint8_t picopass[] = {0x06, 0x32, 0x0A, 0xB1, 0xC0};
    static const uint8_t seos[] = {0x05, 0x31, 0x2E, 0x8D, 0x1A, 0x40};
    SeaderPacsBits bits = {0};

    munit_assert_true(seader_pacs_bits_unpack(picopass, sizeof(picopass), &bits));
    munit_assert_uint8(bits.bit_length, ==, 26U);
    munit_assert_uint64(bits.value, ==, 0xC82AC7ULL);

    munit_assert_true(seader_pacs_bits_unpack(seos, sizeof(seos), &bits));
    munit_assert_uint8(bits.bit_length, ==, 35U);
    munit_assert_uint64(bits.value, ==, 0x1897468D2ULL);
    return MUNIT_OK;
}

static MunitResult test_rejects_invalid_pacs_bits(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    static const uint8_t empty[] = {0x00};
    static const uint8_t invalid_unused[] = {0x08, 0xFF};
    static const uint8_t nonzero_padding[] = {0x03, 0xFF};
    SeaderPacsBits bits = {0};
    munit_assert_false(seader_pacs_bits_unpack(empty, sizeof(empty), &bits));
    munit_assert_false(seader_pacs_bits_unpack(invalid_unused, sizeof(invalid_unused), &bits));
    munit_assert_false(seader_pacs_bits_unpack(nonzero_padding, sizeof(nonzero_padding), &bits));
    return MUNIT_OK;
}

static MunitTest cases[] = {
    {(char*)"/live-picopass-seos", test_live_picopass_and_seos_pacs, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/invalid", test_rejects_invalid_pacs_bits, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_pacs_bits_suite = {"", cases, NULL, 1, MUNIT_SUITE_OPTION_NONE};
