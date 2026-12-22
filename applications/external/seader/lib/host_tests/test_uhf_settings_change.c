#include "munit.h"

#include "uhf_settings_change.h"

/* A scripted radio: `answers` holds the result of each apply in order, and every profile
   asked for is recorded. */
typedef struct {
    const bool* answers;
    SeaderUhfProfile asked[4];
    unsigned count;
} Radio;

static bool radio_apply(void* context, SeaderUhfProfile profile) {
    Radio* radio = context;
    munit_assert_uint(radio->count, <, 4);
    radio->asked[radio->count] = profile;
    return radio->answers[radio->count++];
}

static MunitResult
    test_scan_power_is_tried_and_left_once(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const bool answers[] = {true, true};
    Radio radio = {.answers = answers};
    munit_assert_int(
        seader_uhf_settings_change(true, radio_apply, &radio), ==, SeaderUhfSettingsChangeApplied);
    munit_assert_uint(radio.count, ==, 2);
    munit_assert_int(radio.asked[0], ==, SeaderUhfProfileScanTrial);
    munit_assert_int(radio.asked[1], ==, SeaderUhfProfileWanted);
    return MUNIT_OK;
}

/* Review of the scan-power path: a refused scan power used to put the read profile on the
   radio twice. Once is enough: it is the profile from before the edit. */
static MunitResult
    test_refused_scan_power_restores_once(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const bool answers[] = {false, true};
    Radio radio = {.answers = answers};
    munit_assert_int(
        seader_uhf_settings_change(true, radio_apply, &radio), ==, SeaderUhfSettingsChangeRejected);
    munit_assert_uint(radio.count, ==, 2);
    munit_assert_int(radio.asked[1], ==, SeaderUhfProfileWanted);
    return MUNIT_OK;
}

/* The same review: a restore that failed once and then succeeded was reported as "UHF
   restore failed" although the radio was back on the saved profile. */
static MunitResult
    test_restore_that_recovers_is_not_a_lost_radio(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const bool accepted[] = {true, false, true};
    Radio radio = {.answers = accepted};
    munit_assert_int(
        seader_uhf_settings_change(true, radio_apply, &radio), ==, SeaderUhfSettingsChangeApplied);
    munit_assert_uint(radio.count, ==, 3);

    const bool refused[] = {false, false, true};
    radio = (Radio){.answers = refused};
    munit_assert_int(
        seader_uhf_settings_change(true, radio_apply, &radio), ==, SeaderUhfSettingsChangeRejected);
    return MUNIT_OK;
}

static MunitResult
    test_radio_left_on_scan_power_is_lost(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const bool answers[] = {true, false, false};
    Radio radio = {.answers = answers};
    munit_assert_int(
        seader_uhf_settings_change(true, radio_apply, &radio),
        ==,
        SeaderUhfSettingsChangeRadioLost);
    munit_assert_uint(radio.count, ==, 3);
    return MUNIT_OK;
}

static MunitResult test_other_settings_roll_back(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const bool applied[] = {true};
    Radio radio = {.answers = applied};
    munit_assert_int(
        seader_uhf_settings_change(false, radio_apply, &radio),
        ==,
        SeaderUhfSettingsChangeApplied);
    munit_assert_uint(radio.count, ==, 1);

    const bool rolled_back[] = {false, true};
    radio = (Radio){.answers = rolled_back};
    munit_assert_int(
        seader_uhf_settings_change(false, radio_apply, &radio),
        ==,
        SeaderUhfSettingsChangeRejected);
    munit_assert_int(radio.asked[1], ==, SeaderUhfProfilePrevious);

    const bool lost[] = {false, false};
    radio = (Radio){.answers = lost};
    munit_assert_int(
        seader_uhf_settings_change(false, radio_apply, &radio),
        ==,
        SeaderUhfSettingsChangeRadioLost);
    munit_assert_uint(radio.count, ==, 2);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/scan-power-tried-and-left-once", test_scan_power_is_tried_and_left_once, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/refused-scan-power-restores-once", test_refused_scan_power_restores_once, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/recovered-restore-is-not-lost", test_restore_that_recovers_is_not_a_lost_radio, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/radio-left-on-scan-power-is-lost", test_radio_left_on_scan_power_is_lost, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/other-settings-roll-back", test_other_settings_roll_back, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_uhf_settings_change_suite = {
    "/uhf-settings-change", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
