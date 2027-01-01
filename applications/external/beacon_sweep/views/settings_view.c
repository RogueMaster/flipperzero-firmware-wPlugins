#include "settings_view.h"
#include <gui/modules/variable_item_list.h>
#include <string.h>

static const uint16_t k_dwell_options[] = {5, 10, 15, 30, 60};
static const char* k_dwell_labels[] = {"5s", "10s", "15s", "30s", "60s"};
#define DWELL_OPTION_COUNT (sizeof(k_dwell_options) / sizeof(k_dwell_options[0]))

static const int8_t k_thresh_options[] = {-90, -85, -82, -78, -72, -65};
static const char* k_thresh_labels[] = {"-90dB", "-85dB", "-82dB", "-78dB", "-72dB", "-65dB"};
#define THRESH_OPTION_COUNT (sizeof(k_thresh_options) / sizeof(k_thresh_options[0]))

static const char* k_scan_state_labels[] = {"Stopped", "Running", "Paused"};
static const char* k_on_off_labels[] = {"OFF", "ON"};

enum {
    SettingsRowScan = 0,
    SettingsRowDwell,
    SettingsRowRfThresh,
    SettingsRow315Am,
    SettingsRow433Am,
    SettingsRow433Fm,
    SettingsRow868Am,
    SettingsRow868Fm,
    SettingsRow915Fm,
    SettingsRowSound,
    SettingsRowRepeatSound,
    SettingsRowVibro,
    SettingsRowSdLog,
    SettingsRowClearList,
};

struct SettingsView {
    VariableItemList* list;
    VariableItem* item_scan;
    VariableItem* item_dwell;
    VariableItem* item_rf_thresh;
    VariableItem* item_band[ScanTargetCount];
    VariableItem* item_sound;
    VariableItem* item_repeat_sound;
    VariableItem* item_vibro;
    VariableItem* item_sd_log;
    VariableItem* item_clear;

    ScanState scan_state;
    BeaconSweepConfig config;

    SettingsViewCallbacks callbacks;
    void* cb_context;
};

static uint8_t dwell_to_index(uint16_t sec) {
    for(uint8_t i = 0; i < DWELL_OPTION_COUNT; i++) {
        if(k_dwell_options[i] == sec) return i;
    }
    return 1; /* 10s default */
}

static uint8_t thresh_to_index(int8_t dbm) {
    for(uint8_t i = 0; i < THRESH_OPTION_COUNT; i++) {
        if(k_thresh_options[i] == dbm) return i;
    }
    return 2; /* -82 dBm default */
}

static void settings_scan_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx > 2) idx = 0;
    instance->scan_state = (ScanState)idx;
    variable_item_set_current_value_text(item, k_scan_state_labels[idx]);
    if(instance->callbacks.on_scan_state_change) {
        instance->callbacks.on_scan_state_change(instance->scan_state, instance->cb_context);
    }
}

static void settings_dwell_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= DWELL_OPTION_COUNT) idx = 1;
    instance->config.dwell_time_sec = k_dwell_options[idx];
    variable_item_set_current_value_text(item, k_dwell_labels[idx]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_rf_thresh_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    if(idx >= THRESH_OPTION_COUNT) idx = 2;
    instance->config.subghz_raw_rssi_threshold = k_thresh_options[idx];
    variable_item_set_current_value_text(item, k_thresh_labels[idx]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_band_changed_common(VariableItem* item, ScanTargetId target) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    bool enabled = (idx != 0);
    instance->config.target_enabled[target] = enabled;
    variable_item_set_current_value_text(item, k_on_off_labels[enabled ? 1 : 0]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_315_am_changed(VariableItem* item) {
    settings_band_changed_common(item, ScanTargetSub315Am);
}
static void settings_433_am_changed(VariableItem* item) {
    settings_band_changed_common(item, ScanTargetSub433Am);
}
static void settings_433_fm_changed(VariableItem* item) {
    settings_band_changed_common(item, ScanTargetSub433Fm);
}
static void settings_868_am_changed(VariableItem* item) {
    settings_band_changed_common(item, ScanTargetSub868Am);
}
static void settings_868_fm_changed(VariableItem* item) {
    settings_band_changed_common(item, ScanTargetSub868Fm);
}
static void settings_915_fm_changed(VariableItem* item) {
    settings_band_changed_common(item, ScanTargetSub915Fm);
}

static void settings_sound_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    bool enabled = (idx != 0);
    instance->config.sound_enabled = enabled;
    variable_item_set_current_value_text(item, k_on_off_labels[enabled ? 1 : 0]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_repeat_sound_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    bool enabled = (idx != 0);
    instance->config.repeat_sound_enabled = enabled;
    variable_item_set_current_value_text(item, k_on_off_labels[enabled ? 1 : 0]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_vibro_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    bool enabled = (idx != 0);
    instance->config.vibro_enabled = enabled;
    variable_item_set_current_value_text(item, k_on_off_labels[enabled ? 1 : 0]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_sd_log_changed(VariableItem* item) {
    SettingsView* instance = variable_item_get_context(item);
    uint8_t idx = variable_item_get_current_value_index(item);
    bool enabled = (idx != 0);
    instance->config.sd_logging_enabled = enabled;
    variable_item_set_current_value_text(item, k_on_off_labels[enabled ? 1 : 0]);
    if(instance->callbacks.on_config_change) {
        instance->callbacks.on_config_change(&instance->config, instance->cb_context);
    }
}

static void settings_enter_cb(void* context, uint32_t index) {
    SettingsView* instance = context;
    if(index == SettingsRowClearList) {
        if(instance->callbacks.on_clear_list) {
            instance->callbacks.on_clear_list(instance->cb_context);
        }
    } else if(index == SettingsRowScan) {
        ScanState next = (instance->scan_state == ScanStateRunning) ? ScanStatePaused :
                                                                      ScanStateRunning;
        instance->scan_state = next;
        variable_item_set_current_value_index(instance->item_scan, (uint8_t)next);
        variable_item_set_current_value_text(instance->item_scan, k_scan_state_labels[next]);
        if(instance->callbacks.on_scan_state_change) {
            instance->callbacks.on_scan_state_change(next, instance->cb_context);
        }
    }
}

SettingsView* settings_view_alloc(const BeaconSweepConfig* initial_config) {
    SettingsView* instance = malloc(sizeof(SettingsView));
    furi_check(instance != NULL);
    memset(instance, 0, sizeof(SettingsView));

    if(initial_config) {
        instance->config = *initial_config;
    } else {
        beacon_config_set_defaults(&instance->config);
    }
    instance->scan_state = ScanStateRunning;

    instance->list = variable_item_list_alloc();
    variable_item_list_set_enter_callback(instance->list, settings_enter_cb, instance);

    instance->item_scan =
        variable_item_list_add(instance->list, "Scan", 3, settings_scan_changed, instance);
    instance->item_dwell = variable_item_list_add(
        instance->list, "Dwell Time", DWELL_OPTION_COUNT, settings_dwell_changed, instance);
    instance->item_rf_thresh = variable_item_list_add(
        instance->list, "RF Thresh", THRESH_OPTION_COUNT, settings_rf_thresh_changed, instance);
    instance->item_band[ScanTargetSub315Am] =
        variable_item_list_add(instance->list, "315.00 AM", 2, settings_315_am_changed, instance);
    instance->item_band[ScanTargetSub433Am] =
        variable_item_list_add(instance->list, "433.92 AM", 2, settings_433_am_changed, instance);
    instance->item_band[ScanTargetSub433Fm] =
        variable_item_list_add(instance->list, "433.92 FM", 2, settings_433_fm_changed, instance);
    instance->item_band[ScanTargetSub868Am] =
        variable_item_list_add(instance->list, "868.35 AM", 2, settings_868_am_changed, instance);
    instance->item_band[ScanTargetSub868Fm] =
        variable_item_list_add(instance->list, "868.35 FM", 2, settings_868_fm_changed, instance);
    instance->item_band[ScanTargetSub915Fm] =
        variable_item_list_add(instance->list, "915.00 FM", 2, settings_915_fm_changed, instance);
    instance->item_sound = variable_item_list_add(
        instance->list, "Sound Alerts", 2, settings_sound_changed, instance);
    instance->item_repeat_sound = variable_item_list_add(
        instance->list, "Repeat Beep", 2, settings_repeat_sound_changed, instance);
    instance->item_vibro =
        variable_item_list_add(instance->list, "Vibro", 2, settings_vibro_changed, instance);
    instance->item_sd_log =
        variable_item_list_add(instance->list, "SD Logging", 2, settings_sd_log_changed, instance);
    instance->item_clear = variable_item_list_add(instance->list, "Clear List", 1, NULL, instance);
    variable_item_set_current_value_text(instance->item_clear, "[OK]");

    settings_view_sync_state(instance, instance->scan_state, &instance->config);
    return instance;
}

void settings_view_free(SettingsView* instance) {
    if(!instance) return;
    variable_item_list_free(instance->list);
    free(instance);
}

View* settings_view_get_view(SettingsView* instance) {
    return variable_item_list_get_view(instance->list);
}

void settings_view_set_callbacks(
    SettingsView* instance,
    const SettingsViewCallbacks* callbacks,
    void* context) {
    if(callbacks) {
        instance->callbacks = *callbacks;
    }
    instance->cb_context = context;
}

void settings_view_sync_state(
    SettingsView* instance,
    ScanState state,
    const BeaconSweepConfig* config) {
    if(!instance) return;
    instance->scan_state = state;
    if(config) {
        instance->config = *config;
    }

    variable_item_set_current_value_index(instance->item_scan, (uint8_t)state);
    variable_item_set_current_value_text(instance->item_scan, k_scan_state_labels[state]);

    uint8_t d_idx = dwell_to_index(instance->config.dwell_time_sec);
    variable_item_set_current_value_index(instance->item_dwell, d_idx);
    variable_item_set_current_value_text(instance->item_dwell, k_dwell_labels[d_idx]);

    uint8_t t_idx = thresh_to_index(instance->config.subghz_raw_rssi_threshold);
    variable_item_set_current_value_index(instance->item_rf_thresh, t_idx);
    variable_item_set_current_value_text(instance->item_rf_thresh, k_thresh_labels[t_idx]);

    for(size_t i = 0; i < ScanTargetCount; i++) {
        uint8_t v = instance->config.target_enabled[i] ? 1 : 0;
        variable_item_set_current_value_index(instance->item_band[i], v);
        variable_item_set_current_value_text(instance->item_band[i], k_on_off_labels[v]);
    }

    uint8_t snd_v = instance->config.sound_enabled ? 1 : 0;
    variable_item_set_current_value_index(instance->item_sound, snd_v);
    variable_item_set_current_value_text(instance->item_sound, k_on_off_labels[snd_v]);

    uint8_t rep_v = instance->config.repeat_sound_enabled ? 1 : 0;
    variable_item_set_current_value_index(instance->item_repeat_sound, rep_v);
    variable_item_set_current_value_text(instance->item_repeat_sound, k_on_off_labels[rep_v]);

    uint8_t vib_v = instance->config.vibro_enabled ? 1 : 0;
    variable_item_set_current_value_index(instance->item_vibro, vib_v);
    variable_item_set_current_value_text(instance->item_vibro, k_on_off_labels[vib_v]);

    uint8_t log_v = instance->config.sd_logging_enabled ? 1 : 0;
    variable_item_set_current_value_index(instance->item_sd_log, log_v);
    variable_item_set_current_value_text(instance->item_sd_log, k_on_off_labels[log_v]);
}
