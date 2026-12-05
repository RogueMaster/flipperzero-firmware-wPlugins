#include "test_framework.h"
#include "test_suites.h"
#include "fake_transport.h"

#include "desfire/desfire.h"

static const uint8_t GET_VERSION[] = {0x90, 0x60, 0x00, 0x00, 0x00};
static const uint8_t ADDITIONAL_FRAME[] = {0x90, 0xAF, 0x00, 0x00, 0x00};
static const uint8_t SELECT_APP[] = {0x90, 0x5A, 0x00, 0x00, 0x03, 0x5F, 0x84, 0x15, 0x00};
static const uint8_t GET_VALUE_1[] = {0x90, 0x6C, 0x00, 0x00, 0x01, 0x01, 0x00};
static const uint8_t GET_FILE_SETTINGS_1[] = {0x90, 0xF5, 0x00, 0x00, 0x01, 0x01, 0x00};
static const uint8_t OK[] = {0x91, 0x00};

static const DesfireAid MENSA_AID = {{0x5F, 0x84, 0x15}};

static void test_get_version_follows_additional_frames(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t frame1[] = {0x04, 0x01, 0x02, 0x01, 0x00, 0x1A, 0x05, 0x91, 0xAF};
    const uint8_t frame2[] = {0x04, 0x01, 0x01, 0x01, 0x04, 0x1A, 0x05, 0x91, 0xAF};
    const uint8_t frame3[] = {
        0x04,
        0x11,
        0x22,
        0x33,
        0x44,
        0x55,
        0x66,
        0xB9,
        0x0C,
        0x18,
        0x45,
        0x10,
        0x11,
        0x18,
        0x91,
        0x00};
    FAKE_EXPECT(&fake, GET_VERSION, frame1);
    FAKE_EXPECT(&fake, ADDITIONAL_FRAME, frame2);
    FAKE_EXPECT(&fake, ADDITIONAL_FRAME, frame3);

    DesfireVersion version;
    ASSERT_EQ_INT(DesfireStatusOk, desfire_get_version(&fake.transport, &version));
    ASSERT_TRUE(fake_transport_done(&fake));

    const uint8_t uid[] = {0x04, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    ASSERT_EQ_MEM(uid, version.uid, sizeof(uid));
    ASSERT_EQ_INT(0x01, version.hardware.major_version);
    ASSERT_EQ_INT(0x04, version.software.minor_version);
    ASSERT_EQ_INT(0x11, version.production_week);
    ASSERT_EQ_INT(0x18, version.production_year);
    ASSERT_EQ_INT(DesfireGenerationEv1, desfire_version_get_generation(&version));
    ASSERT_EQ_STR("EV1", desfire_generation_get_name(desfire_version_get_generation(&version)));
    ASSERT_EQ_INT(8192, desfire_version_get_storage_bytes(&version));
}

static void test_select_application_sends_aid(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    FAKE_EXPECT(&fake, SELECT_APP, OK);

    ASSERT_EQ_INT(DesfireStatusOk, desfire_select_application(&fake.transport, &MENSA_AID));
    ASSERT_TRUE(fake_transport_done(&fake));
}

static void test_select_missing_application(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t not_found[] = {0x91, 0xA0};
    FAKE_EXPECT(&fake, SELECT_APP, not_found);

    ASSERT_EQ_INT(
        DesfireStatusApplicationNotFound, desfire_select_application(&fake.transport, &MENSA_AID));
}

static void test_get_value_is_little_endian(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t value[] = {0xE8, 0x1C, 0x00, 0x00, 0x91, 0x00};
    FAKE_EXPECT(&fake, GET_VALUE_1, value);

    int32_t result = 0;
    ASSERT_EQ_INT(DesfireStatusOk, desfire_get_value(&fake.transport, 1, &result));
    ASSERT_EQ_INT(7400, result);
}

static void test_get_value_negative(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t value[] = {0xFF, 0xFF, 0xFF, 0xFF, 0x91, 0x00};
    FAKE_EXPECT(&fake, GET_VALUE_1, value);

    int32_t result = 0;
    ASSERT_EQ_INT(DesfireStatusOk, desfire_get_value(&fake.transport, 1, &result));
    ASSERT_EQ_INT(-1, result);
}

static void test_get_value_rejects_short_answer(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t value[] = {0xE8, 0x1C, 0x91, 0x00};
    FAKE_EXPECT(&fake, GET_VALUE_1, value);

    int32_t result = 0;
    ASSERT_EQ_INT(DesfireStatusMalformedResponse, desfire_get_value(&fake.transport, 1, &result));
}

static void test_get_value_file_settings(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t settings[] = {
        0x02,
        0x00,
        0x20,
        0xF1,
        0x00,
        0x00,
        0x00,
        0x00,
        0x40,
        0x42,
        0x0F,
        0x00,
        0x08,
        0x07,
        0x00,
        0x00,
        0x01,
        0x91,
        0x00};
    FAKE_EXPECT(&fake, GET_FILE_SETTINGS_1, settings);

    DesfireValueFileSettings result;
    ASSERT_EQ_INT(DesfireStatusOk, desfire_get_value_file_settings(&fake.transport, 1, &result));
    ASSERT_EQ_INT(0, result.lower_limit);
    ASSERT_EQ_INT(1000000, result.upper_limit);
    ASSERT_EQ_INT(1800, result.limited_credit_value);
    ASSERT_TRUE(result.limited_credit_enabled);
}

static void test_get_value_file_settings_of_data_file(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t settings[] = {0x00, 0x00, 0x50, 0xE5, 0x20, 0x00, 0x00, 0x91, 0x00};
    FAKE_EXPECT(&fake, GET_FILE_SETTINGS_1, settings);

    DesfireValueFileSettings result;
    ASSERT_EQ_INT(
        DesfireStatusWrongFileType, desfire_get_value_file_settings(&fake.transport, 1, &result));
}

static void test_read_data_encodes_offset_and_length(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t read[] = {
        0x90, 0xBD, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00};
    const uint8_t data[] = {'E', 'U', 'R', 0x03, 0x91, 0x00};
    FAKE_EXPECT(&fake, read, data);

    uint8_t result[4];
    ASSERT_EQ_INT(
        DesfireStatusOk, desfire_read_data(&fake.transport, 0, 0, result, sizeof(result)));
    ASSERT_EQ_MEM("EUR\x03", result, sizeof(result));
}

static void test_transport_failure(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    fake_transport_expect_failure(&fake, SELECT_APP, sizeof(SELECT_APP));

    ASSERT_EQ_INT(
        DesfireStatusTransportError, desfire_select_application(&fake.transport, &MENSA_AID));
}

static void test_iso_status_word_means_not_desfire(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t iso_error[] = {0x6A, 0x82};
    FAKE_EXPECT(&fake, SELECT_APP, iso_error);

    ASSERT_EQ_INT(
        DesfireStatusNotDesfire, desfire_select_application(&fake.transport, &MENSA_AID));
}

void desfire_test_suite(void) {
    RUN_TEST(test_get_version_follows_additional_frames);
    RUN_TEST(test_select_application_sends_aid);
    RUN_TEST(test_select_missing_application);
    RUN_TEST(test_get_value_is_little_endian);
    RUN_TEST(test_get_value_negative);
    RUN_TEST(test_get_value_rejects_short_answer);
    RUN_TEST(test_get_value_file_settings);
    RUN_TEST(test_get_value_file_settings_of_data_file);
    RUN_TEST(test_read_data_encodes_offset_and_length);
    RUN_TEST(test_transport_failure);
    RUN_TEST(test_iso_status_word_means_not_desfire);
}
