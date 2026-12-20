#include "munit.h"

#include "usb_sam_reader_logic.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t commands[3][SEADER_USB_SAM_MAX_APDU];
    uint16_t command_lengths[3];
    size_t calls;
    bool fail_first;
    bool fail_get_response;
} ExchangeFixture;

static bool fake_transceive(
    void* context,
    const uint8_t* command,
    uint16_t command_length,
    uint8_t* response,
    uint16_t response_capacity,
    uint16_t* response_length) {
    ExchangeFixture* fixture = context;
    munit_assert_size(fixture->calls, <, 3);
    memcpy(fixture->commands[fixture->calls], command, command_length);
    fixture->command_lengths[fixture->calls] = command_length;
    if((fixture->calls == 0U && fixture->fail_first) ||
       (fixture->calls == 1U && fixture->fail_get_response)) {
        fixture->calls++;
        return false;
    }

    static const uint8_t first[] = {0xAA, 0x61, 0x02};
    static const uint8_t second[] = {0xBB, 0xCC, 0x90, 0x00};
    const uint8_t* selected = fixture->calls == 0 ? first : second;
    uint16_t selected_length = fixture->calls == 0 ? sizeof(first) : sizeof(second);
    munit_assert_uint16(selected_length, <=, response_capacity);
    memcpy(response, selected, selected_length);
    *response_length = selected_length;
    fixture->calls++;
    return true;
}

static MunitResult test_normalizes_wudf_grace_command(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t input[] = {0x00, 0xDA, 0x02, 0x63, 0x02, 0x11, 0x22, 0x00};
    const uint8_t expected[] = {
        0xA0, 0xDA, 0x02, 0x63, 0x00, 0x00, 0x02, 0x11, 0x22, 0x00, 0x00};
    uint8_t output[32] = {0};
    uint16_t length =
        seader_usb_sam_normalize_command(output, sizeof(output), input, sizeof(input));
    munit_assert_uint16(length, ==, sizeof(expected));
    munit_assert_memory_equal(sizeof(expected), output, expected);
    return MUNIT_OK;
}

static MunitResult test_chains_get_response(
    const MunitParameter params[],
    void* context) {
    (void)params;
    ExchangeFixture* fixture = context;
    const uint8_t command[] = {0x00, 0xCA, 0x00, 0x00, 0x00};
    const uint8_t expected_response[] = {0xAA, 0xBB, 0xCC, 0x90, 0x00};
    const uint8_t expected_get_response[] = {0x00, 0xC0, 0x00, 0x00, 0x02};
    uint8_t response[32] = {0};
    uint8_t scratch[SEADER_USB_SAM_MAX_APDU] = {0};
    uint16_t response_length = 0;
    const SeaderUsbSamApduService service = {
        .context = fixture,
        .transceive = fake_transceive,
    };

    munit_assert_true(seader_usb_sam_exchange(
        &service,
        command,
        sizeof(command),
        response,
        sizeof(response),
        &response_length,
        scratch,
        sizeof(scratch)));
    munit_assert_size(fixture->calls, ==, 2);
    munit_assert_memory_equal(
        sizeof(expected_get_response), fixture->commands[1], expected_get_response);
    munit_assert_uint16(response_length, ==, sizeof(expected_response));
    munit_assert_memory_equal(sizeof(expected_response), response, expected_response);
    return MUNIT_OK;
}

static MunitResult test_normalize_preserves_incomplete_apdu(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t incomplete[] = {0x00, 0xDA, 0x02, 0x63, 0x03, 0x11};
    uint8_t output[16] = {0};
    munit_assert_uint16(seader_usb_sam_normalize_command(
        output, sizeof(output), incomplete, sizeof(incomplete)), ==, sizeof(incomplete));
    munit_assert_uint8(output[0], ==, 0xA0);
    munit_assert_memory_equal(sizeof(incomplete) - 1U, output + 1U, incomplete + 1U);
    munit_assert_uint16(seader_usb_sam_normalize_command(
        output, sizeof(incomplete) - 1U, incomplete, sizeof(incomplete)), ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_reader_failure_returns_apdu_status(
    const MunitParameter params[], void* context) {
    (void)params;
    ExchangeFixture* fixture = context;
    fixture->fail_first = true;
    const uint8_t command[] = {0x00, 0xCA, 0x00, 0x00, 0x00};
    uint8_t response[8] = {0};
    uint8_t scratch[SEADER_USB_SAM_MAX_APDU] = {0};
    uint16_t response_length = 0;
    const SeaderUsbSamApduService service = {.context = fixture, .transceive = fake_transceive};
    munit_assert_true(seader_usb_sam_exchange(
        &service, command, sizeof(command), response, sizeof(response),
        &response_length, scratch, sizeof(scratch)));
    munit_assert_uint16(response_length, ==, 2U);
    munit_assert_uint8(response[0], ==, 0x6FU);
    munit_assert_uint8(response[1], ==, 0x00U);
    return MUNIT_OK;
}

static MunitResult test_get_response_failure_returns_apdu_status(
    const MunitParameter params[], void* context) {
    (void)params;
    ExchangeFixture* fixture = context;
    fixture->fail_get_response = true;
    const uint8_t command[] = {0x00, 0xCA, 0x00, 0x00, 0x00};
    uint8_t response[8] = {0};
    uint8_t scratch[SEADER_USB_SAM_MAX_APDU] = {0};
    uint16_t response_length = 0;
    const SeaderUsbSamApduService service = {.context = fixture, .transceive = fake_transceive};
    munit_assert_true(seader_usb_sam_exchange(
        &service, command, sizeof(command), response, sizeof(response),
        &response_length, scratch, sizeof(scratch)));
    munit_assert_size(fixture->calls, ==, 2U);
    munit_assert_uint16(response_length, ==, 2U);
    munit_assert_uint8(response[0], ==, 0x6FU);
    munit_assert_uint8(response[1], ==, 0x00U);
    return MUNIT_OK;
}

static void* setup(const MunitParameter params[], void* user_data) {
    (void)params;
    (void)user_data;
    return calloc(1, sizeof(ExchangeFixture));
}

static void tear_down(void* fixture) {
    free(fixture);
}

static MunitTest tests[] = {
    {"/normalize-wudf",
     test_normalizes_wudf_grace_command,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {"/get-response", test_chains_get_response, setup, tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    {"/incomplete-apdu", test_normalize_preserves_incomplete_apdu, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/reader-failure", test_reader_failure_returns_apdu_status, setup, tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    {"/get-response-failure", test_get_response_failure_returns_apdu_status, setup, tear_down, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_usb_sam_reader_logic_suite = {
    "/usb-sam-reader", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
