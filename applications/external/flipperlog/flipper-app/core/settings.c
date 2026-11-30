#include "settings.h"

#include <furi_hal.h>
#include <flipper_format/flipper_format.h>
#include <storage/storage.h>

#include "../config.h"
#include "record.h"

static const FlipperLogOption flipperlog_port_options[] = {
    {FuriHalSerialIdUsart, "13, 14"},
    {FuriHalSerialIdLpuart, "15, 16"},
};

static const FlipperLogOption flipperlog_baud_rate_options[] = {
    {9600, "9600"},
    {19200, "19200"},
    {38400, "38400"},
    {57600, "57600"},
    {115200, "115200"},
    {230400, "230400"},
    {460800, "460800"},
    {921600, "921600"},
};

static const FlipperLogOption flipperlog_scrollback_options[] = {
    {50, "50"},
    {100, "100"},
    {200, "200"},
    {400, "400"},
};

static const FlipperLogOption flipperlog_min_level_options[] = {
    {FlipperLogRecordTypeDebug, "Debug"},
    {FlipperLogRecordTypeInfo, "Info"},
    {FlipperLogRecordTypeWarn, "Warn"},
    {FlipperLogRecordTypeError, "Error"},
};

static const FlipperLogOption flipperlog_visibility_options[] = {
    {true, "Show"},
    {false, "Hide"},
};

static const FlipperLogOption flipperlog_level_label_options[] = {
    {FlipperLogLevelLabelWord, "Word"},
    {FlipperLogLevelLabelLetter, "Letter"},
    {FlipperLogLevelLabelHidden, "Hide"},
};

static const FlipperLogOption flipperlog_time_options[] = {
    {FlipperLogTimeClock, "Clock"},
    {FlipperLogTimeUptime, "Uptime"},
    {FlipperLogTimeMillis, "Millis"},
    {FlipperLogTimeHidden, "Hide"},
};

static const FlipperLogOption flipperlog_side_panel_options[] = {
    {FlipperLogSidePanelCounters, "Counts"},
    {FlipperLogSidePanelDevice, "Device"},
    {FlipperLogSidePanelHidden, "Hide"},
};

static const FlipperLogOption flipperlog_offline_after_options[] = {
    {0, "Off"},
    {5, "5 s"},
    {10, "10 s"},
    {30, "30 s"},
    {60, "60 s"},
};

static const FlipperLogOption flipperlog_alert_options[] = {
    {FlipperLogAlertOff, "Off"},
    {FlipperLogAlertError, "Error"},
    {FlipperLogAlertWarn, "Warn+Error"},
};

static const FlipperLogOption flipperlog_toggle_options[] = {
    {true, "On"},
    {false, "Off"},
};

#define SETTING(setting_name, setting_key, setting_options, setting_fallback) \
    {                                                                         \
        .name = setting_name,                                                 \
        .key = setting_key,                                                   \
        .options = setting_options,                                           \
        .options_count = COUNT_OF(setting_options),                           \
        .fallback = setting_fallback,                                         \
    }

const FlipperLogSettingInfo flipperlog_setting_info[FlipperLogSettingCount] = {
    [FlipperLogSettingPort] =
        SETTING("UART pins", "Port", flipperlog_port_options, FuriHalSerialIdUsart),
    [FlipperLogSettingBaudRate] =
        SETTING("Baud rate", "BaudRate", flipperlog_baud_rate_options, 115200),
    [FlipperLogSettingScrollback] =
        SETTING("Scrollback", "Scrollback", flipperlog_scrollback_options, 200),
    [FlipperLogSettingMinLevel] =
        SETTING("Min level", "MinLevel", flipperlog_min_level_options, FlipperLogRecordTypeDebug),
    [FlipperLogSettingOtherLines] =
        SETTING("Other lines", "OtherLines", flipperlog_visibility_options, true),
    [FlipperLogSettingHeartbeatLines] =
        SETTING("Heartbeat lines", "HeartbeatLines", flipperlog_visibility_options, false),
    [FlipperLogSettingLevelLabel] = SETTING(
        "Level label",
        "LevelLabel",
        flipperlog_level_label_options,
        FlipperLogLevelLabelWord),
    [FlipperLogSettingTime] =
        SETTING("Time", "Time", flipperlog_time_options, FlipperLogTimeClock),
    [FlipperLogSettingSidePanel] = SETTING(
        "Side panel",
        "SidePanel",
        flipperlog_side_panel_options,
        FlipperLogSidePanelCounters),
    [FlipperLogSettingOfflineAfter] =
        SETTING("Offline after", "OfflineAfter", flipperlog_offline_after_options, 10),
    [FlipperLogSettingAlert] =
        SETTING("Alert on", "Alert", flipperlog_alert_options, FlipperLogAlertError),
    [FlipperLogSettingAlertVibration] =
        SETTING("Alert vibration", "AlertVibration", flipperlog_toggle_options, true),
    [FlipperLogSettingAlertLed] =
        SETTING("Alert LED", "AlertLed", flipperlog_toggle_options, true),
};

static bool flipperlog_settings_find_option(
    const FlipperLogSettingInfo* info,
    uint32_t value,
    size_t* index) {
    for(size_t i = 0; i < info->options_count; i++) {
        if(info->options[i].value == value) {
            *index = i;
            return true;
        }
    }

    return false;
}

void flipperlog_settings_reset(FlipperLogSettings* settings) {
    furi_assert(settings);

    for(size_t i = 0; i < FlipperLogSettingCount; i++) {
        settings->values[i] = flipperlog_setting_info[i].fallback;
    }
}

void flipperlog_settings_load(FlipperLogSettings* settings) {
    furi_assert(settings);

    flipperlog_settings_reset(settings);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* file_type = furi_string_alloc();
    uint32_t version = 0;

    if(flipper_format_file_open_existing(file, FLIPPERLOG_SETTINGS_PATH) &&
       flipper_format_read_header(file, file_type, &version) &&
       furi_string_equal_str(file_type, FLIPPERLOG_SETTINGS_FILE_TYPE) &&
       version == FLIPPERLOG_SETTINGS_FILE_VERSION) {
        for(size_t i = 0; i < FlipperLogSettingCount; i++) {
            const FlipperLogSettingInfo* info = &flipperlog_setting_info[i];
            uint32_t value = 0;
            size_t index = 0;

            if(flipper_format_rewind(file) &&
               flipper_format_read_uint32(file, info->key, &value, 1) &&
               flipperlog_settings_find_option(info, value, &index)) {
                settings->values[i] = value;
            }
        }
    }

    furi_string_free(file_type);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

bool flipperlog_settings_save(const FlipperLogSettings* settings) {
    furi_assert(settings);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);

    bool saved = flipper_format_file_open_always(file, FLIPPERLOG_SETTINGS_PATH) &&
                 flipper_format_write_header_cstr(
                     file, FLIPPERLOG_SETTINGS_FILE_TYPE, FLIPPERLOG_SETTINGS_FILE_VERSION);

    for(size_t i = 0; saved && i < FlipperLogSettingCount; i++) {
        saved = flipper_format_write_uint32(
            file, flipperlog_setting_info[i].key, &settings->values[i], 1);
    }

    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);

    return saved;
}

bool flipperlog_settings_equal(const FlipperLogSettings* a, const FlipperLogSettings* b) {
    return memcmp(a->values, b->values, sizeof(a->values)) == 0;
}

size_t flipperlog_settings_option_index(
    const FlipperLogSettings* settings,
    FlipperLogSetting setting) {
    size_t index = 0;

    flipperlog_settings_find_option(
        &flipperlog_setting_info[setting], settings->values[setting], &index);

    return index;
}

uint8_t flipperlog_settings_rx_pin(const FlipperLogSettings* settings) {
    return settings->values[FlipperLogSettingPort] == FuriHalSerialIdLpuart ?
               FLIPPERLOG_LPUART_RX_PIN :
               FLIPPERLOG_USART_RX_PIN;
}
