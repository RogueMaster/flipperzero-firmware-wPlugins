#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <lib/subghz/subghz_setting.h>

#define TPMS_DEFAULT_PRESET_NAME "TPMS_FSK"

/** Preload missing TPMS CC1101 modulation presets into SubGhzSetting. */
void tpms_presets_preload(SubGhzSetting* setting);

/** Inspect CC1101_MDMCFG2 in preset register data; returns true for ASK/OOK. */
bool tpms_preset_is_ook(const uint8_t* preset_data);

/** Short 2-character label for the receiver bottom status bar. */
const char* tpms_preset_short_label(const char* preset_name);
