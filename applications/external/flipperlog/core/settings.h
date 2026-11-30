#pragma once

#include <furi.h>

// * settings appear on screen in this order
typedef enum {
    FlipperLogSettingPort,
    FlipperLogSettingBaudRate,
    FlipperLogSettingScrollback,
    FlipperLogSettingMinLevel,
    FlipperLogSettingOtherLines,
    FlipperLogSettingHeartbeatLines,
    FlipperLogSettingLevelLabel,
    FlipperLogSettingTime,
    FlipperLogSettingSidePanel,
    FlipperLogSettingOfflineAfter,
    FlipperLogSettingAlert,
    FlipperLogSettingAlertVibration,
    FlipperLogSettingAlertLed,

    FlipperLogSettingCount,
} FlipperLogSetting;

typedef enum {
    FlipperLogLevelLabelWord,
    FlipperLogLevelLabelLetter,
    FlipperLogLevelLabelHidden,
} FlipperLogLevelLabel;

// * new values go at the end, the numbers are what the settings file stores
typedef enum {
    FlipperLogTimeClock,
    FlipperLogTimeUptime,
    FlipperLogTimeHidden,
    FlipperLogTimeMillis,
} FlipperLogTime;

// * Hidden and Counters keep the numbers the old Show and Hide options were saved with
typedef enum {
    FlipperLogSidePanelHidden,
    FlipperLogSidePanelCounters,
    FlipperLogSidePanelDevice,
} FlipperLogSidePanel;

typedef enum {
    FlipperLogAlertOff,
    FlipperLogAlertError,
    FlipperLogAlertWarn,
} FlipperLogAlert;

typedef struct {
    uint32_t value;
    const char* label;
} FlipperLogOption;

typedef struct {
    const char* name;
    const char* key;
    const FlipperLogOption* options;
    size_t options_count;
    uint32_t fallback;
} FlipperLogSettingInfo;

typedef struct {
    uint32_t values[FlipperLogSettingCount];
} FlipperLogSettings;

extern const FlipperLogSettingInfo flipperlog_setting_info[FlipperLogSettingCount];

void flipperlog_settings_reset(FlipperLogSettings* settings);
void flipperlog_settings_load(FlipperLogSettings* settings);
bool flipperlog_settings_save(const FlipperLogSettings* settings);
bool flipperlog_settings_equal(const FlipperLogSettings* a, const FlipperLogSettings* b);

size_t
    flipperlog_settings_option_index(const FlipperLogSettings* settings, FlipperLogSetting setting);
uint8_t flipperlog_settings_rx_pin(const FlipperLogSettings* settings);
