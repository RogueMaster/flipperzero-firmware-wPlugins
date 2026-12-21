#pragma once

#include <stdbool.h>
#include <stdint.h>

#define UHF_SETTINGS_PLUGIN_APP_ID      "plugin_uhf_settings"
#define UHF_SETTINGS_PLUGIN_API_VERSION 2U

enum {
    SeaderUhfRegionCn900 = 0x01U,
    SeaderUhfRegionUs = 0x02U,
    SeaderUhfRegionEu = 0x03U,
    SeaderUhfRegionCn800 = 0x04U,
    SeaderUhfRegionKr = 0x06U,
    SeaderUhfChannelAuto = 0xFFU,
    SeaderUhfPowerMinCdbm = 1800U,
    SeaderUhfPowerMaxCdbm = 2600U,
};

typedef struct {
    uint8_t region;
    uint16_t power_cdbm;
    uint16_t scan_power_cdbm;
    uint8_t channel;
} SeaderUhfSettings;

typedef struct Submenu Submenu;
typedef void (*SeaderUhfSettingsMenuCallback)(void* context, uint32_t item);

typedef enum {
    SeaderUhfSettingsItemRegion,
    SeaderUhfSettingsItemPower,
    SeaderUhfSettingsItemScanPower,
    SeaderUhfSettingsItemChannel,
    SeaderUhfSettingsItemReset,
    SeaderUhfSettingsItemCount,
} SeaderUhfSettingsItem;

void seader_uhf_settings_default_from_flipper_region(
    SeaderUhfSettings* settings,
    const char* flipper_region);
void seader_uhf_settings_sio_profile(SeaderUhfSettings* settings);
void seader_uhf_settings_scan_profile(SeaderUhfSettings* settings);
uint8_t seader_uhf_settings_max_channel(uint8_t region);
bool seader_uhf_settings_valid(const SeaderUhfSettings* settings);
bool seader_uhf_settings_select(
    SeaderUhfSettings* settings,
    SeaderUhfSettingsItem item,
    const char* flipper_region,
    uint16_t max_power_cdbm);

typedef struct {
    const char* name;
    bool (*load)(SeaderUhfSettings* settings, const char* flipper_region);
    bool (*save)(const SeaderUhfSettings* settings);
    void (*defaults)(SeaderUhfSettings* settings, const char* flipper_region);
    uint8_t (*max_channel)(uint8_t region);
    bool (*valid)(const SeaderUhfSettings* settings);
    void (*render_menu)(
        Submenu* submenu,
        const SeaderUhfSettings* settings,
        SeaderUhfSettingsMenuCallback callback,
        void* context,
        uint32_t selected,
        uint16_t max_power_cdbm);
    bool (*select)(
        SeaderUhfSettings* settings,
        SeaderUhfSettingsItem item,
        const char* flipper_region,
        uint16_t max_power_cdbm);
} PluginUhfSettings;
