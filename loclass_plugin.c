#include "loclass_plugin.h"

#include "plugin_loader.h"

#include <flipper_application/flipper_application.h>

#define SEADER_LOCLASS_PLUGIN_PATH APP_ASSETS_PATH("plugins/plugin_loclass.fal")

bool seader_loclass_plugin_open(SeaderLoclassPlugin* plugin) {
    if(!plugin) return false;
    if(plugin->manager || plugin->api) return plugin->manager && plugin->api;

    const SeaderPluginSpec spec = {
        LOCLASS_PLUGIN_APP_ID, LOCLASS_PLUGIN_API_VERSION, SEADER_LOCLASS_PLUGIN_PATH};
    plugin->api = seader_plugin_load(&spec, &plugin->manager);
    return plugin->api != NULL;
}

void seader_loclass_plugin_close(SeaderLoclassPlugin* plugin) {
    if(!plugin) return;
    plugin->api = NULL;
    seader_plugin_unload(&plugin->manager);
}
