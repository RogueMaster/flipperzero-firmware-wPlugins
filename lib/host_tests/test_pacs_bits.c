#include "munit.h"
#include "pacs_bits.h"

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
    {(char*)"/invalid", test_rejects_invalid_pacs_bits, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_pacs_bits_suite = {"", cases, NULL, 1, MUNIT_SUITE_OPTION_NONE};
