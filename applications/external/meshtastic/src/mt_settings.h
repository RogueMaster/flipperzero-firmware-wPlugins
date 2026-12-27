// What the user has switched on and off, kept on the SD card between runs.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>
#include <storage/storage.h>

typedef enum {
    MtFriendAlertOff,
    MtFriendAlertFriends,
    MtFriendAlertFavorites, // friends and the radio's favorites
} MtFriendAlert;

typedef enum {
    MtMorseVibroOff,
    MtMorseVibroDirect,
    MtMorseVibroAll,
} MtMorseVibro;

typedef enum {
    MtAlarmOff,
    MtAlarmSensors,
    MtAlarmSensorsAndBell,
} MtAlarmSetting;

typedef enum {
    MtClockOffsetUnknown,
    MtClockOffsetLearned,
    MtClockOffsetChosen,
} MtClockOffsetSource;

typedef struct {
    bool buzz; // a direct message vibrates and lights the screen
    bool blink; // any message blinks the LED
    bool log; // messages are appended to messages.txt
    // The speaker plays the radio's ringtone for a direct message or a bell, and a chirp
    // for a channel message; the radio's External Notification alerts are switched on.
    bool speaker;
    // The alarm: a siren, a strobe and the whole screen until OK. For Detection Sensor
    // messages, or for those and any message with the bell in it.
    MtAlarmSetting alarm;
    // 433 MHz weather sensors are listened for, and the chosen one (MT_SENSOR_NONE for
    // none) is spoken for on the mesh.
    bool sensors;
    uint32_t sensor_bridged;
    // Received messages read out in Morse on the vibration motor, to feel in a pocket:
    // none, direct ones, or all. And the speed of that and of the keyer.
    bool morse_keyer; // "Key in Morse..." in the compose list
    bool desk_clock; // the desk clock comes up when USB power does
    MtMorseVibro morse_vibro;
    uint8_t morse_wpm;
    // A friend (or with + favs, one of the radio's favorites) heard straight after being
    // away is announced.
    MtFriendAlert friend_alert;
    uint32_t friends[16];
    uint8_t friend_count;
    bool capture; // every frame from the radio goes to a capture file on the SD card
    bool set_clock; // the radio is given the Flipper's time after it connects
    // The Flipper's clock is local time: how far it is ahead of UTC, in minutes. Learned
    // from a radio that has the time, or chosen in the settings.
    MtClockOffsetSource clock_source;
    int32_t clock_offset_min;
    // The serial line's speed, which has to be the radio's (its serial module's baud).
    uint32_t baud;
} MtSettings;

// The speeds the settings offer, slowest first; 115200 is the app's default (a radio's is 38400).
#define MT_BAUD_COUNT 6
extern const uint32_t mt_bauds[MT_BAUD_COUNT];

// The saved settings, or the defaults (everything on) for what is not saved.
void mt_settings_load(Storage* storage, MtSettings* settings);
// False when the card would not take them; they still hold until the app closes.
bool mt_settings_save(Storage* storage, const MtSettings* settings);
