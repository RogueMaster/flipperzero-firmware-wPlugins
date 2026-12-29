#include "subghz_wardriving_settings.h"
#include <lib/toolbox/value_index.h>

enum SubGhzSettingIndex {
    SubGhzSettingIndexFrequency,
    SubGhzSettingIndexModulation,
    SubGhzSettingIndexHopping,

    SubGhzSettingIndexBinRAW,
    SubGhzSettingIndexRepeater,
    SubGhzSettingIndexRemoveDuplicates,
    SubGhzSettingIndexDeleteOldSignals,
    SubGhzSettingIndexAutosave,
    SubGhzSettingIndexIgnoreList,
    SubGhzSettingIndexGps,

    SubGhzSettingIndexSound,
    SubGhzSettingIndexResetToDefault,
    SubGhzSettingIndexLock,
    SubGhzSettingIndexRssiThreshold,
    SubGhzSettingIndexCount,
};
_Static_assert(SubGhzSettingIndexCount <= 16, "Take the memory for more rows in subghz_alloc()");

#define RAW_THRESHOLD_RSSI_COUNT 11
static const char* const raw_threshold_rssi_text[RAW_THRESHOLD_RSSI_COUNT] = {
    "-----",
    "-85.0",
    "-80.0",
    "-75.0",
    "-70.0",
    "-65.0",
    "-60.0",
    "-55.0",
    "-50.0",
    "-45.0",
    "-40.0",

};
static const float raw_threshold_rssi_value[RAW_THRESHOLD_RSSI_COUNT] = {
    -90.0f,
    -85.0f,
    -80.0f,
    -75.0f,
    -70.0f,
    -65.0f,
    -60.0f,
    -55.0f,
    -50.0f,
    -45.0f,
    -40.0f,
};

#define HOPPING_MODE_COUNT 12
static const char* const hopping_mode_text[HOPPING_MODE_COUNT] = {
    "OFF",
    "-90dBm",
    "-85dBm",
    "-80dBm",
    "-75dBm",
    "-70dBm",
    "-65dBm",
    "-60dBm",
    "-55dBm",
    "-50dBm",
    "-45dBm",
    "-40dBm",

};
static const float hopping_mode_value[HOPPING_MODE_COUNT] = {
    NAN,
    -90.0f,
    -85.0f,
    -80.0f,
    -75.0f,
    -70.0f,
    -65.0f,
    -60.0f,
    -55.0f,
    -50.0f,
    -45.0f,
    -40.0f,
};

#define COMBO_BOX_COUNT 2

static const uint32_t bin_raw_value[COMBO_BOX_COUNT] = {
    SubGhzProtocolFlag_Decodable,
    SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_BinRAW,
};

static const char* const combobox_text[COMBO_BOX_COUNT] = {
    "OFF",
    "ON",
};

// Same order as SubGhzRepeaterState
static const char* const repeater_text[SubGhzRepeaterStateCount] = {
    "OFF",
    "Normal",
    "Long",
    "Short",
};

static void subghz_settings_config_show_frequency(SubGhz* subghz, VariableItem* item) {
    char text_buf[10] = " -----";
    if(!subghz->last_settings->enable_hopping) {
        subghz_format_frequency(subghz->last_settings->frequency, text_buf, sizeof(text_buf));
    }
    variable_item_set_current_value_text(item, text_buf);
}

// RX goes on behind this screen: restart it, or the next signal is stored with settings that the
// radio does not use yet. If it was stopped for lack of memory, it stays off
static void subghz_settings_config_rx_restart(SubGhz* subghz) {
    if(subghz->state_notifications != SubGhzNotificationStateIDLE) subghz_rx_restart(subghz);
}

static void subghz_settings_config_set_frequency(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    if(!subghz->last_settings->enable_hopping) {
        subghz->last_settings->frequency = subghz_setting_get_frequency(setting, index);
        // This row starts from it, and RX, which sets it too, may be off
        subghz_setting_set_default_frequency(setting, subghz->last_settings->frequency);
        subghz_settings_config_show_frequency(subghz, item);
        subghz_settings_config_rx_restart(subghz);
    } else {
        variable_item_set_current_value_index(
            item, subghz_setting_get_frequency_default_index(setting));
    }
}

static void subghz_settings_config_set_preset(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    variable_item_set_current_value_text(item, subghz_setting_get_preset_name(setting, index));
    subghz->last_settings->preset_index = index;
    subghz_settings_config_rx_restart(subghz);
}

static void subghz_settings_config_set_hopping(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);
    VariableItem* frequency_item =
        variable_item_list_get(subghz->variable_item_list, SubGhzSettingIndexFrequency);

    subghz->last_settings->enable_hopping = index != 0;
    subghz->last_settings->hopping_threshold = hopping_mode_value[index];
    subghz_wardriving_txrx_hopper_set_state(
        subghz->txrx, index != 0 ? SubGhzHopperStateRunning : SubGhzHopperStateOFF);
    subghz_settings_config_rx_restart(subghz);

    variable_item_set_current_value_text(item, hopping_mode_text[index]);
    variable_item_set_current_value_index(
        frequency_item, subghz_setting_get_frequency_default_index(setting));
    subghz_settings_config_show_frequency(subghz, frequency_item);
    variable_item_set_item_label(item, index ? "Hopping RSSI" : "Hopping");
}

static void subghz_settings_config_set_bin_raw(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, combobox_text[index]);
    subghz->last_settings->filter = bin_raw_value[index];
}

// The repeater needs it on
static void subghz_settings_config_show_bin_raw(SubGhz* subghz, VariableItem* item) {
    const bool on = subghz_bin_raw_is_on(subghz);
    variable_item_set_current_value_index(item, on);
    variable_item_set_current_value_text(item, combobox_text[on]);
    variable_item_set_locked(
        item,
        subghz->last_settings->repeater_state != SubGhzRepeaterStateOff,
        "Turn off\nRepeater\nto do that!");
}

// Opens on this row the next time
static void subghz_settings_config_leave(SubGhz* subghz, uint32_t row, SubGhzCustomEvent event) {
    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneReceiverConfig, row);
    view_dispatcher_send_custom_event(subghz->view_dispatcher, event);
}

static void subghz_settings_config_set_repeater(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    if(subghz->last_settings->repeater_state == SubGhzRepeaterStateOff) {
        // The repeater keeps no signals. Only ask if that loses any
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        const bool unsaved = subghz_wardriving_history_get_unsaved(subghz->history) > 0;
        if(!unsaved) subghz_wardriving_history_reset(subghz->history);
        furi_mutex_release(subghz->history_mutex);
        if(unsaved) {
            subghz_settings_config_leave(
                subghz, SubGhzSettingIndexRepeater, SubGhzCustomEventSceneSettingRepeater);
            return;
        }
    }

    variable_item_set_current_value_text(item, repeater_text[index]);
    subghz->last_settings->repeater_state = index;
    subghz_settings_config_show_bin_raw(
        subghz, variable_item_list_get(subghz->variable_item_list, SubGhzSettingIndexBinRAW));
}

static void subghz_settings_config_set_raw_threshold_rssi(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, raw_threshold_rssi_text[index]);
    subghz->last_settings->rssi = raw_threshold_rssi_value[index];
}

static void subghz_settings_config_remove_duplicates(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_wardriving_history_remove_duplicates(subghz->history);
    furi_mutex_release(subghz->history_mutex);
}

static void subghz_settings_config_set_duplicates(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, combobox_text[index]);

    subghz->last_settings->remove_duplicates = index;
    if(index) subghz_settings_config_remove_duplicates(subghz);
}

// GPS and Protocol Names keep their values. Read opens next and applies the others
static void subghz_settings_config_reset(SubGhzLastSettings* settings) {
    settings->frequency = SUBGHZ_LAST_SETTING_DEFAULT_FREQUENCY;
    settings->preset_index = SUBGHZ_LAST_SETTING_DEFAULT_PRESET;
    settings->rssi = SUBGHZ_RAW_THRESHOLD_MIN;
    settings->remove_duplicates = false;
    settings->ignore_list_on = false;
    settings->filter = SubGhzProtocolFlag_Decodable;
    settings->repeater_state = SubGhzRepeaterStateOff;
    settings->delete_old_signals = false;
    settings->autosave = false;
    settings->tx_power = 0;
    settings->enable_sound = false;
    settings->enable_hopping = false;
}

static void subghz_settings_config_enter_callback(void* context, uint32_t index) {
    SubGhz* subghz = context;
    switch(index) {
    case SubGhzSettingIndexGps:
        subghz_settings_config_leave(subghz, index, SubGhzCustomEventSceneSettingGps);
        return;
    case SubGhzSettingIndexRemoveDuplicates:
        subghz_settings_config_remove_duplicates(subghz);
        break;
    case SubGhzSettingIndexResetToDefault:
        subghz_settings_config_reset(subghz->last_settings);
        break;
    case SubGhzSettingIndexLock:
        subghz->locked = true;
        break;
    default:
        return;
    }
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventSceneSettingBack);
}

void subghz_settings_config(SubGhz* subghz) {
    VariableItem* item;
    uint8_t value_index;
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

    // The default is the one set last, by RX or by this row
    item = subghz_row_add(
        subghz,
        "Frequency",
        subghz_setting_get_frequency_count(setting),
        subghz_settings_config_set_frequency,
        subghz_setting_get_frequency_default_index(setting),
        NULL);
    subghz_settings_config_show_frequency(subghz, item);

    value_index = subghz->last_settings->preset_index;
    item = subghz_row_add(
        subghz,
        "Modulation",
        subghz_setting_get_preset_count(setting),
        subghz_settings_config_set_preset,
        value_index,
        NULL);
    variable_item_set_current_value_text(
        item, subghz_setting_get_preset_name(setting, value_index));

    // Hopping
    value_index =
        subghz->last_settings->enable_hopping ?
            value_index_float(
                subghz->last_settings->hopping_threshold, hopping_mode_value, HOPPING_MODE_COUNT) :
            0;
    subghz_row_add(
        subghz,
        value_index ? "Hopping RSSI" : "Hopping",
        HOPPING_MODE_COUNT,
        subghz_settings_config_set_hopping,
        value_index,
        hopping_mode_text);

    subghz_settings_config_show_bin_raw(
        subghz,
        subghz_row_add(
            subghz,
            "Bin RAW",
            COMBO_BOX_COUNT,
            subghz_settings_config_set_bin_raw,
            0,
            combobox_text));

    subghz_row_add(
        subghz,
        "Repeater",
        SubGhzRepeaterStateCount,
        subghz_settings_config_set_repeater,
        subghz->last_settings->repeater_state,
        repeater_text);

    subghz_row_add(
        subghz,
        "Remove Duplicates",
        COMBO_BOX_COUNT,
        subghz_settings_config_set_duplicates,
        subghz->last_settings->remove_duplicates,
        combobox_text);

    subghz_row_add_switch(
        subghz, "Delete Old Signals on Full Memory", &subghz->last_settings->delete_old_signals);
    subghz_row_add_switch(subghz, "Autosave", &subghz->last_settings->autosave);

    item = subghz_row_add_switch(subghz, "Ignore List", &subghz->last_settings->ignore_list_on);
    variable_item_set_locked(
        item,
        subghz_ignore_list_is_empty(subghz->ignore_list),
        "List is empty.\nFill it in the\nSub-GHz app.");

    variable_item_list_add(subghz->variable_item_list, "GPS", 1, NULL, NULL);

    // All signals and noise go to the speaker. Read turns it on
    subghz_row_add_switch(subghz, "Sound", &subghz->last_settings->enable_sound);

    // Reset to default
    variable_item_list_add(subghz->variable_item_list, "Reset to Default", 1, NULL, NULL);

    // Lock keyboard
    variable_item_list_add(subghz->variable_item_list, "Lock Keyboard", 1, NULL, NULL);
    variable_item_list_set_enter_callback(
        subghz->variable_item_list, subghz_settings_config_enter_callback, subghz);

    subghz_row_add(
        subghz,
        "RSSI Threshold:",
        RAW_THRESHOLD_RSSI_COUNT,
        subghz_settings_config_set_raw_threshold_rssi,
        value_index_float(
            subghz->last_settings->rssi, raw_threshold_rssi_value, RAW_THRESHOLD_RSSI_COUNT),
        raw_threshold_rssi_text);

    variable_item_list_set_selected_item(
        subghz->variable_item_list,
        scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneReceiverConfig));
    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneReceiverConfig, 0);
}
