#pragma once

#include <gui/view.h>
#include "../beacon_sweep_types.h"

typedef struct SettingsView SettingsView;

typedef struct {
    void (*on_scan_state_change)(ScanState new_state, void* context);
    void (*on_config_change)(const BeaconSweepConfig* new_config, void* context);
    void (*on_clear_list)(void* context);
} SettingsViewCallbacks;

SettingsView* settings_view_alloc(const BeaconSweepConfig* initial_config);
void settings_view_free(SettingsView* instance);

View* settings_view_get_view(SettingsView* instance);

void settings_view_set_callbacks(
    SettingsView* instance,
    const SettingsViewCallbacks* callbacks,
    void* context);

void settings_view_sync_state(
    SettingsView* instance,
    ScanState state,
    const BeaconSweepConfig* config);
