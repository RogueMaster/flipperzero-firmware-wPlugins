#pragma once

#include "../subghz_wardriving_i.h"

#define SUBGHZ_SETTINGS_PLUGIN_APP_ID  "subghz_plugin_settings"
#define SUBGHZ_SETTINGS_PLUGIN_VERSION 1

/** They are a plugin, so their code only takes memory while one of them is open.
 *
 * What the plugin calls in the app has to be in helpers/subghz_wardriving_api.cpp, or it does not
 * load. It may not change the scene, as that unloads the code that is still running: it sends one of
 * the SubGhzCustomEventSceneSetting events */
typedef enum {
    SubGhzSettingsConfig,
    SubGhzSettingsRadio,
    SubGhzSettingsGps,
    SubGhzSettingsCount,
} SubGhzSettings;

/** Add the rows of a screen, at most 16, to variable_item_list. The entry point of the plugin is an
 * array of these, index == SubGhzSettings */
typedef void (*SubGhzSettingsFill)(SubGhz* subghz);

void subghz_settings_config(SubGhz* subghz);
void subghz_settings_radio(SubGhz* subghz);
void subghz_settings_gps(SubGhz* subghz);

/** A row that shows texts[index]. NULL if the caller sets the text */
VariableItem* subghz_row_add(
    SubGhz* subghz,
    const char* label,
    uint8_t count,
    VariableItemChangeCallback callback,
    uint8_t index,
    const char* const* texts);

/** A row for one bool, OFF or ON */
VariableItem* subghz_row_add_switch(SubGhz* subghz, const char* label, bool* value);
