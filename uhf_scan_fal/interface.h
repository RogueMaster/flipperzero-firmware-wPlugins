#pragma once

#include "../uhf_settings_fal/interface.h"
#include <gui/view.h>

#define UHF_SCAN_PLUGIN_APP_ID      "plugin_uhf_scan"
#define UHF_SCAN_PLUGIN_API_VERSION 1U

typedef void (*SeaderUhfScanExitCallback)(void* context);

typedef struct {
    const char* name;
    void* (*alloc)(
        const SeaderUhfSettings* settings,
        SeaderUhfScanExitCallback exit_callback,
        void* exit_context);
    void (*free)(void* context);
    bool (*begin)(void* context);
    void (*request_stop)(void* context);
    View* (*get_view)(void* context);
    const char* (*last_error)(const void* context);
} PluginUhfScan;
