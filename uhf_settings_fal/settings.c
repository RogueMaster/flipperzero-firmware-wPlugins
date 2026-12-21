#include "interface.h"

#include <flipper_application/flipper_application.h>
#include <flipper_format/flipper_format.h>
#include <gui/modules/submenu.h>
#include <storage/storage.h>
#include <stdio.h>

#define SEADER_UHF_SETTINGS_PATH STORAGE_APP_DATA_PATH_PREFIX "/uhf_settings.conf"

static bool plugin_uhf_settings_load(SeaderUhfSettings* settings, const char* flipper_region) {
    if(!settings) return false;
    seader_uhf_settings_default_from_flipper_region(settings, flipper_region);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    uint32_t version = 0U;
    uint32_t region = 0U;
    uint32_t power = 0U;
    uint32_t scan_power = 2000U;
    uint32_t channel = 0U;
    bool loaded = false;
    do {
        if(!flipper_format_file_open_existing(file, SEADER_UHF_SETTINGS_PATH)) break;
        if(!flipper_format_read_header(file, header, &version) ||
           furi_string_cmp_str(header, "Seader UHF Settings") || (version != 1U && version != 2U))
            break;
        if(!flipper_format_read_uint32(file, "Region", &region, 1U) ||
           !flipper_format_read_uint32(file, "PowerCdbm", &power, 1U) ||
           !flipper_format_read_uint32(file, "Channel", &channel, 1U) || region > UINT8_MAX ||
           power > UINT16_MAX || channel > UINT8_MAX)
            break;
        if(version >= 2U && (!flipper_format_read_uint32(file, "ScanPowerCdbm", &scan_power, 1U) ||
                             scan_power > UINT16_MAX))
            break;
        SeaderUhfSettings candidate = {
            .region = (uint8_t)region,
            .power_cdbm = (uint16_t)power,
            .scan_power_cdbm = (uint16_t)scan_power,
            .channel = (uint8_t)channel,
        };
        if(!seader_uhf_settings_valid(&candidate)) break;
        *settings = candidate;
        loaded = true;
    } while(false);
    furi_string_free(header);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    return loaded;
}

static bool plugin_uhf_settings_save(const SeaderUhfSettings* settings) {
    if(!seader_uhf_settings_valid(settings)) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool saved = false;
    do {
        if(!flipper_format_file_open_always(file, SEADER_UHF_SETTINGS_PATH) ||
           !flipper_format_write_header_cstr(file, "Seader UHF Settings", 2U))
            break;
        uint32_t region = settings->region;
        uint32_t power = settings->power_cdbm;
        uint32_t scan_power = settings->scan_power_cdbm;
        uint32_t channel = settings->channel;
        saved = flipper_format_write_uint32(file, "Region", &region, 1U) &&
                flipper_format_write_uint32(file, "PowerCdbm", &power, 1U) &&
                flipper_format_write_uint32(file, "Channel", &channel, 1U) &&
                flipper_format_write_uint32(file, "ScanPowerCdbm", &scan_power, 1U);
    } while(false);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    return saved;
}

static const char* plugin_uhf_settings_region_name(uint8_t region) {
    switch(region) {
    case SeaderUhfRegionCn900:
        return "CN 900";
    case SeaderUhfRegionUs:
        return "US";
    case SeaderUhfRegionEu:
        return "EU";
    case SeaderUhfRegionCn800:
        return "CN 800";
    case SeaderUhfRegionKr:
        return "KR";
    default:
        return "Unknown";
    }
}

static void plugin_uhf_settings_render_menu(
    Submenu* submenu,
    const SeaderUhfSettings* settings,
    SeaderUhfSettingsMenuCallback callback,
    void* context,
    uint32_t selected,
    uint16_t max_power_cdbm) {
    if(!submenu || !settings || !callback) return;
    char label[32];
    submenu_reset(submenu);
    submenu_set_header(submenu, "UHF Settings");
    snprintf(
        label, sizeof(label), "Region: %s", plugin_uhf_settings_region_name(settings->region));
    submenu_add_item(submenu, label, SeaderUhfSettingsItemRegion, callback, context);
    snprintf(
        label,
        sizeof(label),
        "Power: %u dBm%s",
        settings->power_cdbm / 100U,
        settings->power_cdbm > max_power_cdbm ? " (!)" : "");
    submenu_add_item(submenu, label, SeaderUhfSettingsItemPower, callback, context);
    snprintf(
        label,
        sizeof(label),
        "Scan power: %u dBm%s",
        settings->scan_power_cdbm / 100U,
        settings->scan_power_cdbm > max_power_cdbm ? " (!)" : "");
    submenu_add_item(submenu, label, SeaderUhfSettingsItemScanPower, callback, context);
    if(settings->channel == SeaderUhfChannelAuto)
        snprintf(label, sizeof(label), "Channel: Auto");
    else
        snprintf(label, sizeof(label), "Channel: %u", settings->channel);
    submenu_add_item(submenu, label, SeaderUhfSettingsItemChannel, callback, context);
    submenu_add_item(submenu, "Reset defaults", SeaderUhfSettingsItemReset, callback, context);
    submenu_set_selected_item(submenu, selected);
}

static const PluginUhfSettings plugin_uhf_settings = {
    .name = "UHF Settings",
    .load = plugin_uhf_settings_load,
    .save = plugin_uhf_settings_save,
    .defaults = seader_uhf_settings_default_from_flipper_region,
    .max_channel = seader_uhf_settings_max_channel,
    .valid = seader_uhf_settings_valid,
    .render_menu = plugin_uhf_settings_render_menu,
    .select = seader_uhf_settings_select,
};

static const FlipperAppPluginDescriptor plugin_uhf_settings_descriptor = {
    .appid = UHF_SETTINGS_PLUGIN_APP_ID,
    .ep_api_version = UHF_SETTINGS_PLUGIN_API_VERSION,
    .entry_point = &plugin_uhf_settings,
};

const FlipperAppPluginDescriptor* plugin_uhf_settings_ep(void) {
    return &plugin_uhf_settings_descriptor;
}
