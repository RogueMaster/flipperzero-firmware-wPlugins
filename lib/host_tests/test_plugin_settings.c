#include "munit.h"

#include "plugin_settings.h"

static MunitResult test_defaults_enable_every_plugin(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderPluginSettings settings = {0};
    seader_plugin_settings_default(&settings);
    for(SeaderPluginId plugin = SeaderPluginUhf; plugin < SeaderPluginCount; plugin++) {
        munit_assert_true(seader_plugin_settings_is_enabled(&settings, plugin));
    }
    return MUNIT_OK;
}

static MunitResult test_rejected_plugin_can_be_turned_back_off(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderPluginSettings settings;
    seader_plugin_settings_default(&settings);
    munit_assert_false(seader_plugin_settings_apply_enable(
        &settings, SeaderPluginUsbCcid, true, false));
    munit_assert_false(seader_plugin_settings_is_enabled(&settings, SeaderPluginUsbCcid));
    munit_assert_true(seader_plugin_settings_is_enabled(&settings, SeaderPluginUhf));
    munit_assert_true(seader_plugin_settings_is_enabled(&settings, SeaderPluginWiegand));
    return MUNIT_OK;
}

static MunitResult test_permitted_plugin_stays_on(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderPluginSettings settings;
    seader_plugin_settings_default(&settings);
    seader_plugin_settings_set(&settings, SeaderPluginUhf, false);
    munit_assert_true(
        seader_plugin_settings_apply_enable(&settings, SeaderPluginUhf, true, true));
    munit_assert_true(seader_plugin_settings_is_enabled(&settings, SeaderPluginUhf));
    return MUNIT_OK;
}

static MunitTest test_plugin_settings_cases[] = {
    {(char*)"/defaults", test_defaults_enable_every_plugin, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/rejected-auto-off", test_rejected_plugin_can_be_turned_back_off, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/permitted-stays-on", test_permitted_plugin_stays_on, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
};

MunitSuite test_plugin_settings_suite = {
    "/plugin-settings",
    test_plugin_settings_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};

