#pragma once

#include <flipper_application/plugins/plugin_manager.h>
#include <stdint.h>

typedef struct {
    const char* app_id;
    uint32_t api_version;
    const char* path;
} SeaderPluginSpec;

const void* seader_plugin_load(const SeaderPluginSpec* spec, PluginManager** manager_out);
void seader_plugin_unload(PluginManager** manager);

extern const SeaderPluginSpec seader_wiegand_spec;
extern const SeaderPluginSpec seader_uhf_spec;
extern const SeaderPluginSpec seader_usb_reader_spec;
