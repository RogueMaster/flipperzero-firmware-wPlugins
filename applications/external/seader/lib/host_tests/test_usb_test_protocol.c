#include "munit.h"
#include "usb_test_protocol.h"

#include <string.h>

static MunitResult test_round_trip(const MunitParameter params[], void* data) {
    (void)params;
    (void)data;
    const uint8_t payload[] = {0xbbU, 0x01U, 0xe6U, 0x7eU};
    const SeaderTestFrame input = {
        .kind = SeaderTestKindPhysicalRx,
        .port = SeaderTestPortUhf,
        .sequence = 0x1234U,
        .tick_ms = 0x12345678U,
        .payload = payload,
        .length = sizeof(payload),
    };
    uint8_t wire[SEADER_TEST_MAX_FRAME];
    const size_t length = seader_test_encode(wire, sizeof(wire), &input);
    munit_assert_size(length, ==, SEADER_TEST_HEADER_SIZE + sizeof(payload) + 2U);
    SeaderTestParser parser = {0};
    SeaderTestFrame output = {0};
    for(size_t i = 0; i < length - 1U; ++i)
        munit_assert_int(seader_test_parse_byte(&parser, wire[i], &output), ==,
                         SeaderTestParseMore);
    munit_assert_int(seader_test_parse_byte(&parser, wire[length - 1U], &output), ==,
                     SeaderTestParseFrame);
    munit_assert_uint(output.sequence, ==, input.sequence);
    munit_assert_uint(output.tick_ms, ==, input.tick_ms);
    munit_assert_uint(output.length, ==, input.length);
    munit_assert_memory_equal(sizeof(payload), output.payload, payload);
    return MUNIT_OK;
}

static MunitResult test_bad_crc(const MunitParameter params[], void* data) {
    (void)params;
    (void)data;
    const uint8_t payload = 0x2eU;
    const SeaderTestFrame input = {
        .kind = SeaderTestKindVirtualRx,
        .port = SeaderTestPortUhf,
        .payload = &payload,
        .length = 1U,
    };
    uint8_t wire[SEADER_TEST_MAX_FRAME];
    const size_t length = seader_test_encode(wire, sizeof(wire), &input);
    wire[SEADER_TEST_HEADER_SIZE] ^= 1U;
    SeaderTestParser parser = {0};
    SeaderTestFrame output = {0};
    for(size_t i = 0; i < length - 1U; ++i)
        (void)seader_test_parse_byte(&parser, wire[i], &output);
    munit_assert_int(seader_test_parse_byte(&parser, wire[length - 1U], &output), ==,
                     SeaderTestParseInvalid);
    return MUNIT_OK;
}

static MunitResult test_repeated_first_magic_byte(const MunitParameter params[], void* data) {
    (void)params;
    (void)data;
    const uint8_t payload = 0x5aU;
    const SeaderTestFrame input = {
        .kind = SeaderTestKindVirtualRx,
        .port = SeaderTestPortUhf,
        .payload = &payload,
        .length = 1U,
    };
    uint8_t wire[SEADER_TEST_MAX_FRAME];
    const size_t length = seader_test_encode(wire, sizeof(wire), &input);
    SeaderTestParser parser = {0};
    SeaderTestFrame output = {0};
    munit_assert_int(seader_test_parse_byte(&parser, wire[0], &output), ==,
                     SeaderTestParseMore);
    munit_assert_int(seader_test_parse_byte(&parser, wire[0], &output), ==,
                     SeaderTestParseMore);
    for(size_t i = 1U; i + 1U < length; ++i)
        munit_assert_int(seader_test_parse_byte(&parser, wire[i], &output), ==,
                         SeaderTestParseMore);
    munit_assert_int(seader_test_parse_byte(&parser, wire[length - 1U], &output), ==,
                     SeaderTestParseFrame);
    munit_assert_uint(output.length, ==, 1U);
    munit_assert_uint(output.payload[0], ==, payload);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/round-trip", test_round_trip, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/bad-crc", test_bad_crc, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/repeated-first-magic-byte", test_repeated_first_magic_byte, NULL, NULL,
     MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_usb_test_protocol_suite = {"/usb-test-protocol", tests, NULL, 1,
                                           MUNIT_SUITE_OPTION_NONE};
