#pragma once

#include "../uhf_settings_fal/interface.h"
#include <gui/view.h>

#define UHF_SCAN_PLUGIN_APP_ID      "plugin_uhf_scan"
#define UHF_SCAN_PLUGIN_API_VERSION 3U

typedef void (*SeaderUhfScanExitCallback)(void* context);

typedef struct {
    const char* name;
    void* (*alloc)(
        const SeaderUhfSettings* settings,
        SeaderUhfScanExitCallback exit_callback,
        // Called from the scan worker when RF-off could not be confirmed: cut board power.
        SeaderUhfScanExitCallback rf_fault_callback,
        void* callback_context);
    bool (*free)(void* context);
    bool (*begin)(void* context);
    void (*request_stop)(void* context);
    View* (*get_view)(void* context);
    const char* (*last_error)(const void* context);
} PluginUhfScan;
