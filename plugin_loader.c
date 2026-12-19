#include "plugin_loader.h"

#include <loader/firmware_api/firmware_api.h>

void seader_plugin_unload(PluginManager** manager) {
    if(!manager || !*manager) return;
    plugin_manager_free(*manager);
    *manager = NULL;
}

const void* seader_plugin_load(const SeaderPluginSpec* spec, PluginManager** manager_out) {
    if(!spec || !manager_out || *manager_out) return NULL;
    PluginManager* manager =
        plugin_manager_alloc(spec->app_id, spec->api_version, firmware_api_interface);
    if(!manager) return NULL;
    if(plugin_manager_load_single(manager, spec->path) != PluginManagerErrorNone ||
       plugin_manager_get_count(manager) == 0U) {
        plugin_manager_free(manager);
        return NULL;
    }
    const void* entry = plugin_manager_get_ep(manager, 0U);
    if(!entry) {
        plugin_manager_free(manager);
        return NULL;
    }
    *manager_out = manager;
    return entry;
}

