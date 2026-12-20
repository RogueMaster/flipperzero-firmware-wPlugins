#include "munit.h"

#include "reader_identity.h"

#include <string.h>

static MunitResult test_defaults_and_overrides(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderReaderConfig config;
    seader_reader_config_default(&config);
    munit_assert_uint16(config.vid, ==, SEADER_READER_DEFAULT_VID);
    munit_assert_uint16(config.pid, ==, SEADER_READER_DEFAULT_PID);
    munit_assert_string_equal(config.manufacturer, SEADER_READER_DEFAULT_MANUF);
    munit_assert_string_equal(config.product, SEADER_READER_DEFAULT_PRODUCT);

    seader_reader_identity_apply(&config, "Example", "Host Reader", 0x1234U, true);
    munit_assert_string_equal(config.manufacturer, "Example");
    munit_assert_string_equal(config.product, "Host Reader");
    munit_assert_uint16(config.pid, ==, 0x1234U);
    return MUNIT_OK;
}

static MunitResult test_invalid_pid_and_bounded_names(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderReaderConfig config;
    const char* long_name = "0123456789012345678901234567890123456789";
    seader_reader_config_default(&config);
    seader_reader_identity_apply(&config, long_name, NULL, 0U, true);
    munit_assert_size(strlen(config.manufacturer), ==, SEADER_READER_NAME_MAX - 1U);
    munit_assert_uint16(config.pid, ==, SEADER_READER_DEFAULT_PID);
    seader_reader_identity_apply(&config, NULL, NULL, 0x10000U, true);
    munit_assert_uint16(config.pid, ==, SEADER_READER_DEFAULT_PID);
    seader_reader_identity_apply(&config, NULL, NULL, 1U, false);
    munit_assert_uint16(config.pid, ==, SEADER_READER_DEFAULT_PID);
    seader_reader_config_default(NULL);
    seader_reader_identity_apply(NULL, NULL, NULL, 0U, false);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {(char*)"/defaults-overrides", test_defaults_and_overrides, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/validation", test_invalid_pid_and_bounded_names, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_reader_identity_suite = {
    "/reader-identity", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
