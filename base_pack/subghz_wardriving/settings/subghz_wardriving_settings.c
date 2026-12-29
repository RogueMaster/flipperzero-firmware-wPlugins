#include "subghz_wardriving_settings.h"

VariableItem* subghz_row_add(
    SubGhz* subghz,
    const char* label,
    uint8_t count,
    VariableItemChangeCallback callback,
    uint8_t index,
    const char* const* texts) {
    VariableItem* item =
        variable_item_list_add(subghz->variable_item_list, label, count, callback, subghz);
    variable_item_set_current_value_index(item, index);
    if(texts) variable_item_set_current_value_text(item, texts[index]);
    return item;
}

static void subghz_row_switch(VariableItem* item) {
    bool* value = variable_item_get_context(item);
    *value = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, *value ? "ON" : "OFF");
}

VariableItem* subghz_row_add_switch(SubGhz* subghz, const char* label, bool* value) {
    VariableItem* item =
        variable_item_list_add(subghz->variable_item_list, label, 2, subghz_row_switch, value);
    variable_item_set_current_value_index(item, *value);
    subghz_row_switch(item);
    return item;
}

static const SubGhzSettingsFill subghz_settings_fill[SubGhzSettingsCount] = {
    [SubGhzSettingsConfig] = subghz_settings_config,
    [SubGhzSettingsRadio] = subghz_settings_radio,
    [SubGhzSettingsGps] = subghz_settings_gps,
};

static const FlipperAppPluginDescriptor subghz_settings_plugin_descriptor = {
    .appid = SUBGHZ_SETTINGS_PLUGIN_APP_ID,
    .ep_api_version = SUBGHZ_SETTINGS_PLUGIN_VERSION,
    .entry_point = subghz_settings_fill,
};

const FlipperAppPluginDescriptor* subghz_settings_plugin_ep(void) {
    return &subghz_settings_plugin_descriptor;
}
