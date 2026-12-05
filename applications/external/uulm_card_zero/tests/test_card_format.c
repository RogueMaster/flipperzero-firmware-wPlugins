#include "test_framework.h"
#include "test_suites.h"

#include "card/card_format.h"

static void test_amount_with_three_decimals(void) {
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_amount(text, sizeof(text), 7400, 3, "EUR");
    ASSERT_EQ_STR("7,40 EUR", text);
}

static void test_amount_rounds_half_away_from_zero(void) {
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_amount(text, sizeof(text), 1805, 3, "EUR");
    ASSERT_EQ_STR("1,81 EUR", text);
    card_format_amount(text, sizeof(text), -1805, 3, "EUR");
    ASSERT_EQ_STR("-1,81 EUR", text);
}

static void test_amount_below_one(void) {
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_amount(text, sizeof(text), 50, 3, "EUR");
    ASSERT_EQ_STR("0,05 EUR", text);
}

static void test_amount_rounding_to_zero_has_no_sign(void) {
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_amount(text, sizeof(text), -4, 3, "EUR");
    ASSERT_EQ_STR("0,00 EUR", text);
}

static void test_amount_with_fewer_decimals(void) {
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_amount(text, sizeof(text), 742, 2, "EUR");
    ASSERT_EQ_STR("7,42 EUR", text);
    card_format_amount(text, sizeof(text), 7, 0, "CHF");
    ASSERT_EQ_STR("7,00 CHF", text);
}

static void test_amount_extremes_fit_buffer(void) {
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_amount(text, sizeof(text), INT32_MIN, 0, "EUR");
    ASSERT_EQ_STR("-2147483648,00 EUR", text);
}

static void test_chip_name(void) {
    DesfireVersion version = {
        .hardware = {.type = 0x01, .major_version = 0x01, .storage_size = 0x1A}};
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_chip(text, sizeof(text), &version);
    ASSERT_EQ_STR("DESFire EV1 8K", text);
}

static void test_chip_name_of_unknown_generation(void) {
    DesfireVersion version = {
        .hardware = {.type = 0x01, .major_version = 0x42, .storage_size = 0x18}};
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_chip(text, sizeof(text), &version);
    ASSERT_EQ_STR("DESFire unknown 4K", text);
}

static void test_uid(void) {
    DesfireVersion version = {.uid = {0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6}};
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_uid(text, sizeof(text), &version);
    ASSERT_EQ_STR("04A1B2C3D4E5F6", text);
}

static void test_uid_truncates_to_small_buffer(void) {
    DesfireVersion version = {.uid = {0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6}};
    char text[6];
    card_format_uid(text, sizeof(text), &version);
    ASSERT_EQ_STR("04A1", text);
}

static void test_production_date_is_bcd(void) {
    DesfireVersion version = {.production_week = 0x11, .production_year = 0x18};
    char text[CARD_FORMAT_BUFFER_SIZE];
    card_format_production_date(text, sizeof(text), &version);
    ASSERT_EQ_STR("week 11/2018", text);
}

void card_format_test_suite(void) {
    RUN_TEST(test_amount_with_three_decimals);
    RUN_TEST(test_amount_rounds_half_away_from_zero);
    RUN_TEST(test_amount_below_one);
    RUN_TEST(test_amount_rounding_to_zero_has_no_sign);
    RUN_TEST(test_amount_with_fewer_decimals);
    RUN_TEST(test_amount_extremes_fit_buffer);
    RUN_TEST(test_chip_name);
    RUN_TEST(test_chip_name_of_unknown_generation);
    RUN_TEST(test_uid);
    RUN_TEST(test_uid_truncates_to_small_buffer);
    RUN_TEST(test_production_date_is_bcd);
}
