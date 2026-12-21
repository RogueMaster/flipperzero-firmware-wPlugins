#include <string.h>

#include "munit.h"
#include "uhf_frame.h"

static MunitResult test_build_hw_version_probe_frame(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    uint8_t frame[16] = {0};
    size_t frame_len = 0U;
    const uint8_t expected[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x00, 0x04, 0x7E};

    munit_assert_true(
        seader_uhf_build_frame(0x03U, (const uint8_t[]){0x00U}, 1U, frame, sizeof(frame), &frame_len));
    munit_assert_size(frame_len, ==, sizeof(expected));
    munit_assert_memory_equal(sizeof(expected), frame, expected);
    return MUNIT_OK;
}

static MunitResult test_build_awake_policy_frames(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    uint8_t frame[16] = {0};
    size_t frame_len = 0U;
    const uint8_t no_sleep[] = {0xBB, 0x00, 0x1D, 0x00, 0x01, 0x00, 0x1E, 0x7E};
    const uint8_t exit_idle[] = {0xBB, 0x00, 0x04, 0x00, 0x03, 0x00, 0x01, 0x00, 0x08, 0x7E};
    const uint8_t no_sleep_reply[] = {0xBB, 0x01, 0x1D, 0x00, 0x01, 0x00, 0x1F, 0x7E};
    const uint8_t exit_idle_reply[] = {0xBB, 0x01, 0x04, 0x00, 0x01, 0x00, 0x06, 0x7E};
    uint8_t reply[1] = {0xFF};
    size_t reply_len = 0U;

    munit_assert_true(seader_uhf_build_frame(
        0x1DU, (const uint8_t[]){0U}, 1U, frame, sizeof(frame), &frame_len));
    munit_assert_size(frame_len, ==, sizeof(no_sleep));
    munit_assert_memory_equal(sizeof(no_sleep), frame, no_sleep);
    munit_assert_true(seader_uhf_try_parse_frame(
        no_sleep_reply, sizeof(no_sleep_reply), 0x01U, 0x1DU, reply, sizeof(reply), &reply_len));
    munit_assert_size(reply_len, ==, 1U);
    munit_assert_uint8(reply[0], ==, 0U);

    munit_assert_true(seader_uhf_build_frame(
        0x04U, (const uint8_t[]){0U, 1U, 0U}, 3U, frame, sizeof(frame), &frame_len));
    munit_assert_size(frame_len, ==, sizeof(exit_idle));
    munit_assert_memory_equal(sizeof(exit_idle), frame, exit_idle);
    munit_assert_true(seader_uhf_try_parse_frame(
        exit_idle_reply, sizeof(exit_idle_reply), 0x01U, 0x04U, reply, sizeof(reply), &reply_len));
    munit_assert_size(reply_len, ==, 1U);
    munit_assert_uint8(reply[0], ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_parse_module_present_probe_response(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t response[] = {
        0xBB, 0x01, 0x03, 0x00, 0x10, 0x00, 0x4D, 0x31, 0x30, 0x30, 0x20, 0x32,
        0x36, 0x64, 0x42, 0x6D, 0x20, 0x56, 0x31, 0x2E, 0x30, 0x92, 0x7E};
    uint8_t payload[32] = {0};
    size_t payload_len = 0U;
    const uint8_t expected_payload[] = {
        0x00, 0x4D, 0x31, 0x30, 0x30, 0x20, 0x32, 0x36,
        0x64, 0x42, 0x6D, 0x20, 0x56, 0x31, 0x2E, 0x30};

    munit_assert_true(seader_uhf_try_parse_frame(
        response, sizeof(response), 0x01U, 0x03U, payload, sizeof(payload), &payload_len));
    munit_assert_size(payload_len, ==, sizeof(expected_payload));
    munit_assert_memory_equal(sizeof(expected_payload), payload, expected_payload);
    return MUNIT_OK;
}

static MunitResult test_parse_module_missing_probe_response(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    uint8_t payload[8] = {0};
    size_t payload_len = 0U;

    munit_assert_false(
        seader_uhf_try_parse_frame(NULL, 0U, 0x01U, 0x03U, payload, sizeof(payload), &payload_len));
    return MUNIT_OK;
}

static MunitResult test_reject_bad_checksum_probe_response(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t response[] = {
        0xBB, 0x01, 0x03, 0x00, 0x10, 0x00, 0x4D, 0x31, 0x30, 0x30, 0x20, 0x32,
        0x36, 0x64, 0x42, 0x6D, 0x20, 0x56, 0x31, 0x2E, 0x30, 0x93, 0x7E};
    uint8_t payload[32] = {0};
    size_t payload_len = 0U;

    munit_assert_false(seader_uhf_try_parse_frame(
        response, sizeof(response), 0x01U, 0x03U, payload, sizeof(payload), &payload_len));
    return MUNIT_OK;
}

/* a wanted reply behind another whole frame whose payload contains a 0xBB */
static MunitResult test_parse_skips_whole_unwanted_frame(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t other_payload[] = {0xBB, 0x00, 0x39, 0x00, 0x30};
    const uint8_t wanted_payload[] = {0x01, 0x02};
    uint8_t stream[32] = {0};
    size_t first_len = 0U;
    size_t second_len = 0U;
    uint8_t payload[8] = {0};
    size_t payload_len = 0U;

    munit_assert_true(seader_uhf_build_frame(
        0x22U, other_payload, sizeof(other_payload), stream, sizeof(stream), &first_len));
    munit_assert_true(seader_uhf_build_frame(
        0x39U,
        wanted_payload,
        sizeof(wanted_payload),
        stream + first_len,
        sizeof(stream) - first_len,
        &second_len));

    munit_assert_true(seader_uhf_try_parse_frame(
        stream, first_len + second_len, 0x00U, 0x39U, payload, sizeof(payload), &payload_len));
    munit_assert_size(payload_len, ==, sizeof(wanted_payload));
    munit_assert_memory_equal(sizeof(wanted_payload), payload, wanted_payload);
    return MUNIT_OK;
}

/* a stray 0xBB claiming a length past the end must not hide the frame after it */
/* Bridge capture, select-mode reply: BB 01 arrived at 3 ms and the tail 590 ms after the
   command. Both radio paths take their wait from this rule. */
static MunitResult test_started_reply_outlasts_stall(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    munit_assert_uint32(seader_uhf_reply_timeout_ms(0U, 220U), ==, 220U);
    munit_assert_uint32(seader_uhf_reply_timeout_ms(0U, 250U), ==, 250U);
    munit_assert_uint32(seader_uhf_reply_timeout_ms(2U, 220U), >, 590U + 100U);
    munit_assert_uint32(seader_uhf_reply_timeout_ms(7U, 250U), >, 590U + 100U);
    return MUNIT_OK;
}

static MunitResult test_parse_skips_stray_header(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t wanted_payload[] = {0x01, 0x02};
    uint8_t stream[32] = {0xBB, 0x00, 0x00, 0xFF, 0xFF};
    size_t frame_len = 0U;
    uint8_t payload[8] = {0};
    size_t payload_len = 0U;

    munit_assert_true(seader_uhf_build_frame(
        0x39U, wanted_payload, sizeof(wanted_payload), stream + 5U, sizeof(stream) - 5U, &frame_len));

    munit_assert_true(seader_uhf_try_parse_frame(
        stream, 5U + frame_len, 0x00U, 0x39U, payload, sizeof(payload), &payload_len));
    munit_assert_size(payload_len, ==, sizeof(wanted_payload));
    return MUNIT_OK;
}

static MunitTest test_uhf_frame_cases[] = {
    {(char*)"/parse-skips-unwanted-frame", test_parse_skips_whole_unwanted_frame, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/parse-skips-stray-header", test_parse_skips_stray_header, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/build-hw-version", test_build_hw_version_probe_frame, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/build-awake-policy", test_build_awake_policy_frames, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/parse-present", test_parse_module_present_probe_response, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/parse-missing", test_parse_module_missing_probe_response, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/reject-bad-checksum", test_reject_bad_checksum_probe_response, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/started-reply-outlasts-stall", test_started_reply_outlasts_stall, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_uhf_frame_suite = {
    "",
    test_uhf_frame_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
