#pragma once

#include <stdint.h>
#include <stdbool.h>

// UHF module regions
typedef enum {
    WR_CHINA_900 = 1, // Freq_CH-920.125M
    WR_US, // Freq_CH-902.25M
    WR_EU, // Freq_CH-865.1M
    WR_CHINA_800, // Freq_CH-840.125M
    WR_KOREA = 6 // Freq_CH-917.1M
} WorkingRegion;

// UHF module baudrates
static const uint32_t BAUD_RATES[] = {9600, 19200, 115200};
static const uint8_t BAUD_RATES_COUNT = sizeof(BAUD_RATES) / sizeof(BAUD_RATES[0]);
// RF Power Setting
// Transmit power in dBm (the M100 accepts up to 26 dBm). Higher power draws more
// current from the Flipper's 5V rail.
static const uint8_t POWER_DBM[] = {12, 14, 16, 18, 20, 22, 24, 26};
static const uint8_t POWER_DBM_COUNT = sizeof(POWER_DBM) / sizeof(POWER_DBM[0]);
// UHF WorkingArea
static const char* const WORKING_REGIONS_STR[] = {"CN1", "US", "EU", "CN2", "KR"};
static const WorkingRegion WORKING_REGIONS[] = {WR_CHINA_900, WR_US, WR_EU, WR_CHINA_800, WR_KOREA};
static const uint8_t WORKING_REGIONS_COUNT = sizeof(WORKING_REGIONS) / sizeof(WORKING_REGIONS[0]);

// Settings that are kept on the SD card. The module itself forgets its power and region
// when it loses power.
typedef struct {
    bool read_banks; // multi-reads also read the other banks of the tags they find
    uint8_t power; // in dBm; 0 until the user picks one, which leaves it to the module
    uint8_t region; // WorkingRegion, 0 likewise
} UHFSettings;
