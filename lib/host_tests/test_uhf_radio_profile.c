#include "munit.h"
#include "uhf_radio_profile.h"

#include <string.h>

typedef struct {
    uint8_t command;
    uint8_t request[2];
    size_t request_len;
    uint8_t response[2];
    size_t response_len;
} RadioStep;

typedef struct {
    const RadioStep* steps;
    size_t count;
    size_t next;
    size_t fail_at;
} RadioReplay;

static bool replay_exchange(
    void* context,
    uint8_t command,
    const uint8_t* request,
    size_t request_len,
    uint8_t* response,
    size_t response_cap,
    size_t expected_len) {
    RadioReplay* replay = context;
    munit_assert_size(replay->next, <, replay->count);
    const size_t index = replay->next++;
    const RadioStep* step = &replay->steps[index];
    munit_assert_uint8(command, ==, step->command);
    munit_assert_size(request_len, ==, step->request_len);
    munit_assert_size(expected_len, ==, step->response_len);
    if(request_len) munit_assert_memory_equal(request_len, request, step->request);
    if(index == replay->fail_at) return false;
    munit_assert_size(response_cap, >=, expected_len);
    memcpy(response, step->response, expected_len);
    return true;
}

static MunitResult test_saved_fixed_channel(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const SeaderUhfSettings settings = {
        .region = SeaderUhfRegionEu, .power_cdbm = 2400U, .channel = 7U};
    RadioStep steps[] = {
        {0x07U, {SeaderUhfRegionEu}, 1U, {0U}, 1U},
        {0x08U, {0U}, 0U, {SeaderUhfRegionEu}, 1U},
        {0xB6U, {0x09U, 0x60U}, 2U, {0U}, 1U},
        {0xB7U, {0U}, 0U, {0x09U, 0x60U}, 2U},
        {0xADU, {0U}, 1U, {0U}, 1U},
        {0xABU, {7U}, 1U, {0U}, 1U},
        {0xAAU, {0U}, 0U, {7U}, 1U},
    };
    RadioReplay replay = {steps, sizeof(steps) / sizeof(steps[0]), 0U, SIZE_MAX};
    munit_assert_true(seader_uhf_radio_configure(&settings, replay_exchange, &replay));
    munit_assert_size(replay.next, ==, replay.count);
    steps[6].response[0] = 6U;
    replay.next = 0U;
    munit_assert_false(seader_uhf_radio_configure(&settings, replay_exchange, &replay));
    munit_assert_size(replay.next, ==, replay.count);
    return MUNIT_OK;
}

static MunitResult test_sio_auto_hop(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const SeaderUhfSettings settings = {
        .region = SeaderUhfRegionUs, .power_cdbm = 2000U, .channel = SeaderUhfChannelAuto};
    const RadioStep steps[] = {
        {0x07U, {SeaderUhfRegionUs}, 1U, {0U}, 1U},
        {0x08U, {0U}, 0U, {SeaderUhfRegionUs}, 1U},
        {0xB6U, {0x07U, 0xD0U}, 2U, {0U}, 1U},
        {0xB7U, {0U}, 0U, {0x07U, 0xD0U}, 2U},
        {0xADU, {0xFFU}, 1U, {0U}, 1U},
    };
    RadioReplay replay = {steps, sizeof(steps) / sizeof(steps[0]), 0U, SIZE_MAX};
    munit_assert_true(seader_uhf_radio_configure(&settings, replay_exchange, &replay));
    munit_assert_size(replay.next, ==, replay.count);
    return MUNIT_OK;
}

static MunitResult test_readback_and_transport_failure(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const SeaderUhfSettings settings = {
        .region = SeaderUhfRegionEu, .power_cdbm = 2000U, .channel = SeaderUhfChannelAuto};
    const RadioStep wrong_region[] = {
        {0x07U, {SeaderUhfRegionEu}, 1U, {0U}, 1U},
        {0x08U, {0U}, 0U, {SeaderUhfRegionUs}, 1U},
    };
    RadioReplay replay = {wrong_region, 2U, 0U, SIZE_MAX};
    munit_assert_false(seader_uhf_radio_configure(&settings, replay_exchange, &replay));
    munit_assert_size(replay.next, ==, 2U);
    replay.next = 0U;
    replay.fail_at = 0U;
    munit_assert_false(seader_uhf_radio_configure(&settings, replay_exchange, &replay));
    munit_assert_size(replay.next, ==, 1U);
    munit_assert_false(seader_uhf_radio_configure(NULL, replay_exchange, &replay));
    munit_assert_false(seader_uhf_radio_configure(&settings, NULL, &replay));
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/saved-fixed-channel", test_saved_fixed_channel, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/sio-auto-hop", test_sio_auto_hop, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/readback-and-transport-failure", test_readback_and_transport_failure, NULL, NULL,
     MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_uhf_radio_profile_suite = {
    "/uhf-radio-profile", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
