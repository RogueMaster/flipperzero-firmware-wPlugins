/** What the user can set, kept in the app's data folder on the SD card. */
#pragma once

#include <storage/storage.h>

#define LBJ_TRIM_MAX_KHZ 10

typedef struct {
    uint8_t profile; /**< LbjRadioProfile */
    int8_t trim_khz; /**< receive frequency offset, -LBJ_TRIM_MAX_KHZ..LBJ_TRIM_MAX_KHZ */
    bool sound; /**< beep for a new train */
    bool vibro;
    bool log; /**< write received frames to the SD card */
    bool english; /**< route and station names in English, not in Chinese */
} LbjSettings;

/** Read the saved settings; anything missing or out of range gets its default. */
void lbj_settings_load(Storage* storage, LbjSettings* settings);
bool lbj_settings_save(Storage* storage, const LbjSettings* settings);
