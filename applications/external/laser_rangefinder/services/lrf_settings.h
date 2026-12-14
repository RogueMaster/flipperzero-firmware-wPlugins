#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LrfUnitMeters,
    LrfUnitFeet,
    LrfUnitInches,
    LrfUnitCount
} LrfUnit;
typedef enum {
    LrfSpeedAuto,
    LrfSpeedSlow,
    LrfSpeedFast,
    LrfSpeedCount
} LrfSpeed;
typedef enum {
    LrfSettingSpeed,
    LrfSettingUnit,
    LrfSettingScanInterval,
    LrfSettingSound,
    LrfSettingVibration,
    LrfSettingCount,
} LrfSetting;

/* Preferences and calibration share one versioned file; UI gets a copy. */
typedef struct {
    LrfSpeed speed;
    LrfUnit unit;
    uint8_t scan_interval;
    bool sound;
    bool vibration;
    float reference[3];
    float edge_zero[4];
} LrfSettings;

void lrf_settings_defaults(LrfSettings* settings);
void lrf_settings_load(LrfSettings* settings);
bool lrf_settings_save(const LrfSettings* settings);
void lrf_settings_step(LrfSettings* settings, LrfSetting setting, int direction);
const char* lrf_settings_label(LrfSetting setting);
const char* lrf_settings_value_label(const LrfSettings* settings, LrfSetting setting);
uint32_t lrf_settings_scan_interval_ms(const LrfSettings* settings);
