#include "test_framework.h"
#include "test_suites.h"
#include "fake_transport.h"

#include "card/campus_card.h"

static const uint8_t GET_VERSION[] = {0x90, 0x60, 0x00, 0x00, 0x00};
static const uint8_t ADDITIONAL_FRAME[] = {0x90, 0xAF, 0x00, 0x00, 0x00};
static const uint8_t VERSION_FRAME1[] = {0x04, 0x01, 0x02, 0x01, 0x00, 0x1A, 0x05, 0x91, 0xAF};
static const uint8_t VERSION_FRAME2[] = {0x04, 0x01, 0x01, 0x01, 0x04, 0x1A, 0x05, 0x91, 0xAF};
static const uint8_t VERSION_FRAME3[] =
    {0x04, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0xB9, 0x0C, 0x18, 0x45, 0x10, 0x11, 0x18, 0x91, 0x00};

static const uint8_t SELECT_PURSE[] = {0x90, 0x5A, 0x00, 0x00, 0x03, 0x5F, 0x84, 0x15, 0x00};
static const uint8_t READ_CURRENCY[] =
    {0x90, 0xBD, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00};
static const uint8_t GET_BALANCE[] = {0x90, 0x6C, 0x00, 0x00, 0x01, 0x01, 0x00};
static const uint8_t GET_PURSE_SETTINGS[] = {0x90, 0xF5, 0x00, 0x00, 0x01, 0x01, 0x00};

static const uint8_t OK[] = {0x91, 0x00};
static const uint8_t APPLICATION_NOT_FOUND[] = {0x91, 0xA0};
static const uint8_t PERMISSION_DENIED[] = {0x91, 0x9D};
static const uint8_t CURRENCY_EUR[] = {'E', 'U', 'R', 0x03, 0x91, 0x00};
static const uint8_t BALANCE_7400[] = {0xE8, 0x1C, 0x00, 0x00, 0x91, 0x00};
static const uint8_t SETTINGS_CREDIT_1800[] = {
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

static void expect_version(FakeTransport* fake) {
    FAKE_EXPECT(fake, GET_VERSION, VERSION_FRAME1);
    FAKE_EXPECT(fake, ADDITIONAL_FRAME, VERSION_FRAME2);
    FAKE_EXPECT(fake, ADDITIONAL_FRAME, VERSION_FRAME3);
}

static void test_reads_complete_card(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, OK);
    FAKE_EXPECT(&fake, READ_CURRENCY, CURRENCY_EUR);
    FAKE_EXPECT(&fake, GET_BALANCE, BALANCE_7400);
    FAKE_EXPECT(&fake, GET_PURSE_SETTINGS, SETTINGS_CREDIT_1800);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadOk, campus_card_read(&fake.transport, &card));
    ASSERT_TRUE(fake_transport_done(&fake));
    ASSERT_TRUE(card.profile == &purse_profiles[0]);
    ASSERT_EQ_STR("EUR", card.currency);
    ASSERT_EQ_INT(3, card.decimals);
    ASSERT_EQ_INT(7400, card.balance);
    ASSERT_TRUE(card.has_last_transaction);
    ASSERT_EQ_INT(1800, card.last_transaction);
    ASSERT_EQ_INT(0x11, card.version.uid[1]);
}

static void test_card_without_purse_is_unsupported(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, APPLICATION_NOT_FOUND);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadErrorUnsupportedCard, campus_card_read(&fake.transport, &card));
    ASSERT_TRUE(fake_transport_done(&fake));
}

static void test_non_desfire_card_is_unsupported(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    const uint8_t iso_error[] = {0x6D, 0x00};
    FAKE_EXPECT(&fake, GET_VERSION, iso_error);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadErrorUnsupportedCard, campus_card_read(&fake.transport, &card));
}

static void test_card_removed_during_read(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, OK);
    FAKE_EXPECT(&fake, READ_CURRENCY, CURRENCY_EUR);
    fake_transport_expect_failure(&fake, GET_BALANCE, sizeof(GET_BALANCE));

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadErrorCommunication, campus_card_read(&fake.transport, &card));
}

static void test_protected_balance_is_access_denied(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, OK);
    FAKE_EXPECT(&fake, READ_CURRENCY, CURRENCY_EUR);
    FAKE_EXPECT(&fake, GET_BALANCE, PERMISSION_DENIED);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadErrorAccessDenied, campus_card_read(&fake.transport, &card));
}

static void test_unreadable_currency_uses_profile_default(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, OK);
    FAKE_EXPECT(&fake, READ_CURRENCY, PERMISSION_DENIED);
    FAKE_EXPECT(&fake, GET_BALANCE, BALANCE_7400);
    FAKE_EXPECT(&fake, GET_PURSE_SETTINGS, SETTINGS_CREDIT_1800);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadOk, campus_card_read(&fake.transport, &card));
    ASSERT_EQ_STR("EUR", card.currency);
    ASSERT_EQ_INT(3, card.decimals);
}

static void test_garbage_currency_uses_profile_default(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, OK);
    const uint8_t garbage[] = {'X', 'x', 0x00, 0x09, 0x91, 0x00};
    FAKE_EXPECT(&fake, READ_CURRENCY, garbage);
    FAKE_EXPECT(&fake, GET_BALANCE, BALANCE_7400);
    FAKE_EXPECT(&fake, GET_PURSE_SETTINGS, SETTINGS_CREDIT_1800);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadOk, campus_card_read(&fake.transport, &card));
    ASSERT_EQ_STR("EUR", card.currency);
    ASSERT_EQ_INT(3, card.decimals);
}

static void test_last_transaction_is_optional(void) {
    FakeTransport fake;
    fake_transport_init(&fake);
    expect_version(&fake);
    FAKE_EXPECT(&fake, SELECT_PURSE, OK);
    FAKE_EXPECT(&fake, READ_CURRENCY, CURRENCY_EUR);
    FAKE_EXPECT(&fake, GET_BALANCE, BALANCE_7400);
    FAKE_EXPECT(&fake, GET_PURSE_SETTINGS, PERMISSION_DENIED);

    CampusCard card;
    ASSERT_EQ_INT(CampusCardReadOk, campus_card_read(&fake.transport, &card));
    ASSERT_EQ_INT(7400, card.balance);
    ASSERT_TRUE(!card.has_last_transaction);
}

void campus_card_test_suite(void) {
    RUN_TEST(test_reads_complete_card);
    RUN_TEST(test_card_without_purse_is_unsupported);
    RUN_TEST(test_non_desfire_card_is_unsupported);
    RUN_TEST(test_card_removed_during_read);
    RUN_TEST(test_protected_balance_is_access_denied);
    RUN_TEST(test_unreadable_currency_uses_profile_default);
    RUN_TEST(test_garbage_currency_uses_profile_default);
    RUN_TEST(test_last_transaction_is_optional);
}
