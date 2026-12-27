// SPDX-License-Identifier: GPL-3.0-only
#include "mt_settings.h"

#include <flipper_format/flipper_format.h>

#define MT_SETTINGS_PATH    APP_DATA_PATH("settings.txt")
#define MT_SETTINGS_TYPE    "Meshtastic settings"
#define MT_SETTINGS_VERSION 1

const uint32_t mt_bauds[MT_BAUD_COUNT] = {9600, 19200, 38400, 57600, 115200, 230400};

void mt_settings_load(Storage* storage, MtSettings* settings) {
    settings->buzz = true;
    settings->blink = true;
    settings->log = true;
    settings->speaker = false;
    settings->alarm = MtAlarmOff;
    settings->sensors = false;
    settings->sensor_bridged = 0xFFFFFFFFu;
    settings->morse_keyer = false;
    settings->desk_clock = true;
    settings->morse_vibro = MtMorseVibroOff;
    settings->morse_wpm = 12;
    settings->friend_alert = MtFriendAlertFriends;
    settings->friend_count = 0;
    settings->capture = false;
    settings->set_clock = true;
    settings->clock_source = MtClockOffsetUnknown;
    settings->clock_offset_min = 0;
    settings->baud = 115200;

    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* type = furi_string_alloc();
    uint32_t version = 0;
    if(flipper_format_file_open_existing(file, MT_SETTINGS_PATH) &&
       flipper_format_read_header(file, type, &version) &&
       furi_string_equal_str(type, MT_SETTINGS_TYPE) && version == MT_SETTINGS_VERSION) {
        // Each on its own: one that is missing keeps its default.
        bool value;
        if(flipper_format_read_bool(file, "Buzz on direct message", &value, 1)) {
            settings->buzz = value;
        }
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Blink on message", &value, 1)) settings->blink = value;
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Log messages", &value, 1)) settings->log = value;
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Set radio clock", &value, 1)) {
            settings->set_clock = value;
        }
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Speaker", &value, 1)) settings->speaker = value;
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Capture packets", &value, 1)) settings->capture = value;
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "433 sensors", &value, 1)) settings->sensors = value;
        uint32_t bridged = 0;
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "433 sensor on the mesh", &bridged, 1)) {
            settings->sensor_bridged = bridged;
        }
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Morse keyer", &value, 1)) settings->morse_keyer = value;
        flipper_format_rewind(file);
        if(flipper_format_read_bool(file, "Desk clock", &value, 1)) settings->desk_clock = value;
        uint32_t morse = 0;
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Morse vibro", &morse, 1) &&
           morse <= MtMorseVibroAll) {
            settings->morse_vibro = (MtMorseVibro)morse;
        }
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Morse wpm", &morse, 1) && morse >= 5 && morse <= 30) {
            settings->morse_wpm = (uint8_t)morse;
        }
        uint32_t friend_alert = 0, friend_count = 0;
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Friend alert", &friend_alert, 1) &&
           friend_alert <= MtFriendAlertFavorites) {
            settings->friend_alert = (MtFriendAlert)friend_alert;
        }
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Friend count", &friend_count, 1) && friend_count &&
           friend_count <= 16 && flipper_format_rewind(file) &&
           flipper_format_read_uint32(file, "Friends", settings->friends, friend_count)) {
            settings->friend_count = (uint8_t)friend_count;
        }
        uint32_t alarm = 0;
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Alarm", &alarm, 1) &&
           alarm <= MtAlarmSensorsAndBell) {
            settings->alarm = (MtAlarmSetting)alarm;
        }
        uint32_t source = 0;
        int32_t offset = 0;
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Clock offset source", &source, 1) &&
           source <= MtClockOffsetChosen && flipper_format_rewind(file) &&
           flipper_format_read_int32(file, "Clock offset minutes", &offset, 1) &&
           offset >= -14 * 60 && offset <= 14 * 60) {
            settings->clock_source = (MtClockOffsetSource)source;
            settings->clock_offset_min = offset;
        }
        uint32_t baud = 0;
        flipper_format_rewind(file);
        if(flipper_format_read_uint32(file, "Baud", &baud, 1)) {
            for(size_t i = 0; i < MT_BAUD_COUNT; i++) {
                if(mt_bauds[i] == baud) settings->baud = baud;
            }
        }
    }
    furi_string_free(type);
    flipper_format_free(file);
}

bool mt_settings_save(Storage* storage, const MtSettings* settings) {
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool ok = flipper_format_file_open_always(file, MT_SETTINGS_PATH) &&
              flipper_format_write_header_cstr(file, MT_SETTINGS_TYPE, MT_SETTINGS_VERSION) &&
              flipper_format_write_bool(file, "Buzz on direct message", &settings->buzz, 1) &&
              flipper_format_write_bool(file, "Blink on message", &settings->blink, 1) &&
              flipper_format_write_bool(file, "Log messages", &settings->log, 1) &&
              flipper_format_write_bool(file, "Set radio clock", &settings->set_clock, 1) &&
              flipper_format_write_bool(file, "Speaker", &settings->speaker, 1) &&
              flipper_format_write_bool(file, "Capture packets", &settings->capture, 1);
    ok = ok && flipper_format_write_bool(file, "433 sensors", &settings->sensors, 1) &&
         flipper_format_write_uint32(file, "433 sensor on the mesh", &settings->sensor_bridged, 1);
    ok = ok && flipper_format_write_bool(file, "Morse keyer", &settings->morse_keyer, 1) &&
         flipper_format_write_bool(file, "Desk clock", &settings->desk_clock, 1);
    uint32_t morse_vibro = settings->morse_vibro, morse_wpm = settings->morse_wpm;
    ok = ok && flipper_format_write_uint32(file, "Morse vibro", &morse_vibro, 1) &&
         flipper_format_write_uint32(file, "Morse wpm", &morse_wpm, 1);
    uint32_t friend_alert = settings->friend_alert, friend_count = settings->friend_count;
    ok = ok && flipper_format_write_uint32(file, "Friend alert", &friend_alert, 1) &&
         flipper_format_write_uint32(file, "Friend count", &friend_count, 1);
    if(friend_count) {
        ok = ok && flipper_format_write_uint32(file, "Friends", settings->friends, friend_count);
    }
    uint32_t alarm = settings->alarm;
    ok = ok && flipper_format_write_uint32(file, "Alarm", &alarm, 1);
    uint32_t source = settings->clock_source;
    ok = ok && flipper_format_write_uint32(file, "Clock offset source", &source, 1) &&
         flipper_format_write_int32(file, "Clock offset minutes", &settings->clock_offset_min, 1);
    ok = ok && flipper_format_write_uint32(file, "Baud", &settings->baud, 1);
    flipper_format_free(file);
    return ok;
}
