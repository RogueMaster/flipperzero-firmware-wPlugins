#include "munit.h"
#include "uhf_settings_fal/interface.h"

static MunitResult test_flipper_region_defaults(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const struct {
        const char* flipper;
        uint8_t expected;
    } cases[] = {
        {"US", SeaderUhfRegionUs},
        {"EU", SeaderUhfRegionEu},
        {"DE", SeaderUhfRegionEu},
        {"FR", SeaderUhfRegionEu},
        {"CH", SeaderUhfRegionEu},
        {"NO", SeaderUhfRegionEu},
        {"CN", SeaderUhfRegionCn900},
        {"KR", SeaderUhfRegionKr},
        {"CA", SeaderUhfRegionUs},
        {"JP", SeaderUhfRegionUs},
        {"WW", SeaderUhfRegionUs},
        {NULL, SeaderUhfRegionUs},
    };
    for(size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SeaderUhfSettings settings = {0};
        seader_uhf_settings_default_from_flipper_region(&settings, cases[i].flipper);
        munit_assert_uint8(settings.region, ==, cases[i].expected);
        munit_assert_uint16(settings.power_cdbm, ==, 2000U);
        munit_assert_uint16(settings.scan_power_cdbm, ==, 2000U);
        munit_assert_uint8(settings.channel, ==, SeaderUhfChannelAuto);
        munit_assert_true(seader_uhf_settings_valid(&settings));
    }
    return MUNIT_OK;
}

static MunitResult test_saved_override_validation(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUhfSettings settings = {
        .region = SeaderUhfRegionEu,
        .power_cdbm = 2300U,
        .scan_power_cdbm = 2000U,
        .channel = 14U,
    };
    munit_assert_true(seader_uhf_settings_valid(&settings));
    settings.channel = 15U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.channel = SeaderUhfChannelAuto;
    settings.power_cdbm = 1799U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.power_cdbm = 2601U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.power_cdbm = 2050U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.power_cdbm = 2000U;
    settings.scan_power_cdbm = 1799U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.scan_power_cdbm = 2601U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.scan_power_cdbm = 2050U;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    settings.scan_power_cdbm = 2000U;
    settings.region = 0xFFU;
    munit_assert_false(seader_uhf_settings_valid(&settings));
    munit_assert_false(seader_uhf_settings_valid(NULL));
    return MUNIT_OK;
}

static MunitResult test_region_channel_limits(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const struct {
        uint8_t region;
        uint8_t max_channel;
    } cases[] = {
        {SeaderUhfRegionCn900, 19U},
        {SeaderUhfRegionUs, 51U},
        {SeaderUhfRegionEu, 14U},
        {SeaderUhfRegionCn800, 19U},
        {SeaderUhfRegionKr, 31U},
    };
    for(size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SeaderUhfSettings settings = {
            .region = cases[i].region,
            .power_cdbm = 2000U,
            .scan_power_cdbm = 2000U,
            .channel = cases[i].max_channel,
        };
        munit_assert_uint8(
            seader_uhf_settings_max_channel(settings.region), ==, cases[i].max_channel);
        munit_assert_true(seader_uhf_settings_valid(&settings));
        settings.channel++;
        munit_assert_false(seader_uhf_settings_valid(&settings));
    }
    return MUNIT_OK;
}

static MunitResult test_sio_override_restores_saved_profile(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    const SeaderUhfSettings saved = {
        .region = SeaderUhfRegionEu,
        .power_cdbm = 2400U,
        .scan_power_cdbm = 2300U,
        .channel = 7U,
    };
    SeaderUhfSettings active = saved;
    seader_uhf_settings_sio_profile(&active);
    munit_assert_uint8(active.region, ==, SeaderUhfRegionUs);
    munit_assert_uint16(active.power_cdbm, ==, 2000U);
    munit_assert_uint16(active.scan_power_cdbm, ==, 2300U);
    munit_assert_uint8(active.channel, ==, SeaderUhfChannelAuto);
    active = saved;
    munit_assert_uint8(active.region, ==, saved.region);
    munit_assert_uint16(active.power_cdbm, ==, saved.power_cdbm);
    munit_assert_uint8(active.channel, ==, saved.channel);
    seader_uhf_settings_scan_profile(&active);
    munit_assert_uint16(active.power_cdbm, ==, saved.scan_power_cdbm);
    munit_assert_uint8(active.region, ==, saved.region);
    munit_assert_uint8(active.channel, ==, saved.channel);
    return MUNIT_OK;
}

static MunitResult test_menu_selection_policy(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUhfSettings settings = {0};
    seader_uhf_settings_default_from_flipper_region(&settings, "US");
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemRegion, "US", 2600U));
    munit_assert_uint8(settings.region, ==, SeaderUhfRegionEu);
    settings.channel = 14U;
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemRegion, "US", 2600U));
    munit_assert_uint8(settings.region, ==, SeaderUhfRegionCn900);
    munit_assert_uint8(settings.channel, ==, 14U);
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemPower, "US", 2600U));
    munit_assert_uint16(settings.power_cdbm, ==, 2100U);
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemScanPower, "US", 2600U));
    munit_assert_uint16(settings.scan_power_cdbm, ==, 2100U);
    settings.channel = SeaderUhfChannelAuto;
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemChannel, "US", 2600U));
    munit_assert_uint8(settings.channel, ==, 0U);
    settings.channel = 19U;
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemChannel, "US", 2600U));
    munit_assert_uint8(settings.channel, ==, SeaderUhfChannelAuto);
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemReset, "DE", 2600U));
    munit_assert_uint8(settings.region, ==, SeaderUhfRegionEu);
    munit_assert_uint16(settings.power_cdbm, ==, 2000U);
    munit_assert_uint16(settings.scan_power_cdbm, ==, 2000U);
    munit_assert_uint8(settings.channel, ==, SeaderUhfChannelAuto);
    munit_assert_false(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemCount, "DE", 2600U));
    settings.power_cdbm = 2000U;
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemPower, "DE", 2000U));
    munit_assert_uint16(settings.power_cdbm, ==, 1800U);
    settings.scan_power_cdbm = 2000U;
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemScanPower, "DE", 2000U));
    munit_assert_uint16(settings.scan_power_cdbm, ==, 1800U);
    settings.power_cdbm = 2600U;
    munit_assert_true(seader_uhf_settings_select(&settings, SeaderUhfSettingsItemPower, "DE", 2000U));
    munit_assert_uint16(settings.power_cdbm, ==, 1800U);
    return MUNIT_OK;
}

static MunitTest tests[] = {
    {"/flipper-region-defaults", test_flipper_region_defaults, NULL, NULL,
     MUNIT_TEST_OPTION_NONE, NULL},
    {"/saved-override-validation", test_saved_override_validation, NULL, NULL,
     MUNIT_TEST_OPTION_NONE, NULL},
    {"/region-channel-limits", test_region_channel_limits, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/sio-override-restores-saved-profile", test_sio_override_restores_saved_profile, NULL,
     NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {"/menu-selection-policy", test_menu_selection_policy, NULL, NULL, MUNIT_TEST_OPTION_NONE,
     NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_uhf_settings_suite = {"/uhf-settings", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE};
