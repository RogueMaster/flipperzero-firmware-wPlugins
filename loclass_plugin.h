#pragma once

#include "loclass_fal/loclass_interface.h"

#include <flipper_application/plugins/plugin_manager.h>

typedef struct {
    PluginManager* manager;
    const PluginLoclass* api;
} SeaderLoclassPlugin;

bool seader_loclass_plugin_open(SeaderLoclassPlugin* plugin);
void seader_loclass_plugin_close(SeaderLoclassPlugin* plugin);
