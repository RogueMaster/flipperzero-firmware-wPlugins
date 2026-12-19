#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    SeaderPluginUhf,
    SeaderPluginWiegand,
    SeaderPluginUsbCcid,
    SeaderPluginCount,
} SeaderPluginId;

typedef struct {
    bool enabled[SeaderPluginCount];
} SeaderPluginSettings;

void seader_plugin_settings_default(SeaderPluginSettings* settings);
bool seader_plugin_settings_is_enabled(
    const SeaderPluginSettings* settings,
    SeaderPluginId plugin);
void seader_plugin_settings_set(
    SeaderPluginSettings* settings,
    SeaderPluginId plugin,
    bool enabled);
bool seader_plugin_settings_apply_enable(
    SeaderPluginSettings* settings,
    SeaderPluginId plugin,
    bool requested_enabled,
    bool permitted);

