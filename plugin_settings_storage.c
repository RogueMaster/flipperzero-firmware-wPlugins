#include "plugin_settings_storage.h"

#include <flipper_format/flipper_format.h>
#include <storage/storage.h>

#define SEADER_PLUGIN_SETTINGS_PATH STORAGE_APP_DATA_PATH_PREFIX "/plugins.conf"

static const char* seader_plugin_settings_header = "Seader Plugins";
static const uint32_t seader_plugin_settings_version = 1U;
static const char* const seader_plugin_setting_keys[SeaderPluginCount] = {
    [SeaderPluginUhf] = "UHF",
    [SeaderPluginWiegand] = "Wiegand",
    [SeaderPluginUsbCcid] = "USB CCID",
};

void seader_plugin_settings_load(SeaderPluginSettings* settings) {
    if(!settings) return;
    seader_plugin_settings_default(settings);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    uint32_t version = 0U;
    do {
        if(!flipper_format_file_open_existing(file, SEADER_PLUGIN_SETTINGS_PATH)) break;
        if(!flipper_format_read_header(file, header, &version)) break;
        if(furi_string_cmp_str(header, seader_plugin_settings_header) ||
           version != seader_plugin_settings_version)
            break;
        for(size_t i = 0; i < SeaderPluginCount; i++) {
            uint32_t enabled = 1U;
            if(flipper_format_read_uint32(file, seader_plugin_setting_keys[i], &enabled, 1U)) {
                settings->enabled[i] = enabled != 0U;
            }
        }
    } while(false);
    furi_string_free(header);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

bool seader_plugin_settings_save(const SeaderPluginSettings* settings) {
    if(!settings) return false;
    bool saved = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    do {
        if(!flipper_format_file_open_always(file, SEADER_PLUGIN_SETTINGS_PATH)) break;
        if(!flipper_format_write_header_cstr(
               file, seader_plugin_settings_header, seader_plugin_settings_version))
            break;
        saved = true;
        for(size_t i = 0; i < SeaderPluginCount; i++) {
            uint32_t enabled = settings->enabled[i] ? 1U : 0U;
            if(!flipper_format_write_uint32(file, seader_plugin_setting_keys[i], &enabled, 1U)) {
                saved = false;
                break;
            }
        }
    } while(false);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    return saved;
}

