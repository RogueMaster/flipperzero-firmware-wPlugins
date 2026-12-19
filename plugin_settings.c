#include "plugin_settings.h"

void seader_plugin_settings_default(SeaderPluginSettings* settings) {
    if(!settings) return;
    for(size_t i = 0; i < SeaderPluginCount; i++) {
        settings->enabled[i] = true;
    }
}

bool seader_plugin_settings_is_enabled(
    const SeaderPluginSettings* settings,
    SeaderPluginId plugin) {
    return settings && plugin < SeaderPluginCount && settings->enabled[plugin];
}

void seader_plugin_settings_set(
    SeaderPluginSettings* settings,
    SeaderPluginId plugin,
    bool enabled) {
    if(!settings || plugin >= SeaderPluginCount) return;
    settings->enabled[plugin] = enabled;
}

bool seader_plugin_settings_apply_enable(
    SeaderPluginSettings* settings,
    SeaderPluginId plugin,
    bool requested_enabled,
    bool permitted) {
    const bool enabled = requested_enabled && permitted;
    seader_plugin_settings_set(settings, plugin, enabled);
    return enabled;
}

