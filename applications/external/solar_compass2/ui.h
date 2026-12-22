#pragma once

#include <gui/gui.h>
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "i18n.h"

#define SOLAR_COMPASS_INFO_VISIBLE_LINES 5
#define SOLAR_COMPASS_SETTINGS_MAX_ROWS  5

typedef enum {
    SolarCompassScreenMenu,
    SolarCompassScreenStart,
    SolarCompassScreenSettings,
    SolarCompassScreenInfo,
} SolarCompassScreen;

typedef enum {
    SolarCompassSettingAccuracy,
    SolarCompassSettingLatitude,
    SolarCompassSettingLongitude,
    SolarCompassSettingUtc,
    SolarCompassSettingContinent,
    SolarCompassSettingCity,
    SolarCompassSettingHemisphere,
    SolarCompassSettingLanguage,
} SolarCompassSetting;

typedef struct {
    SolarCompassScreen screen;
    SolarCompassConfig config;
    uint8_t menu_cursor;
    uint8_t settings_cursor;
    uint8_t info_scroll;
    uint16_t screen_angle;
    bool return_to_start;
    bool compass_visible;
    bool sun_below_horizon;
    double north_angle;
} SolarCompassUi;

uint8_t solar_compass_settings_row_count(SolarCompassAccuracy accuracy);
SolarCompassSetting solar_compass_setting_at(SolarCompassAccuracy accuracy, uint8_t row);
void solar_compass_ui_draw(Canvas* canvas, const SolarCompassUi* ui);
