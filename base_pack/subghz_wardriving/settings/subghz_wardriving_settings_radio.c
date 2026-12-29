#include "subghz_wardriving_settings.h"
#include <lib/toolbox/value_index.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>

// Same order as SubGhzRadioDeviceType
#define RADIO_DEVICE_COUNT 2
static const char* const radio_device_text[RADIO_DEVICE_COUNT] = {
    "Internal",
    "External",
};

#define DEBUG_COUNTER_COUNT 17
static const char* const debug_counter_text[DEBUG_COUNTER_COUNT] = {
    "+1",
    "+2",
    "+3",
    "+4",
    "+5",
    "+10",
    "+50",
    "OVFL",
    "OFEX",
    "No",
    "-1",
    "-2",
    "-3",
    "-4",
    "-5",
    "-10",
    "-50",
};
static const int32_t debug_counter_val[DEBUG_COUNTER_COUNT] = {
    1,
    2,
    3,
    4,
    5,
    10,
    50,
    65535,
    -2147483647,
    0,
    -1,
    -2,
    -3,
    -4,
    -5,
    -10,
    -50,
};

//TX Power
static const char* const tx_power_text[SUBGHZ_TX_POWER_COUNT] = {
    "Preset",
    "10dBm +",
    "7dBm",
    "5dBm",
    "0dBm",
    "-10dBm",
    "-15dBm",
    "-20dBm",
    "-30dBm",
};

static void subghz_settings_radio_set_device(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    // It takes the internal one if no module answers
    index = subghz_wardriving_txrx_radio_device_set(subghz->txrx, index);
    variable_item_set_current_value_text(item, radio_device_text[index]);
}

static void subghz_settings_radio_set_tx_power(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);

    //Update the Menu Item on screen
    variable_item_set_current_value_text(item, tx_power_text[index]);

    subghz->last_settings->tx_power = index;
}

static void subghz_settings_radio_set_debug_counter(VariableItem* item) {
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, debug_counter_text[index]);
    furi_hal_subghz_set_rolling_counter_mult(debug_counter_val[index]);
}

void subghz_settings_radio(SubGhz* subghz) {
    const uint8_t devices =
        // Only 1 item if external disconnected
        ((subghz_wardriving_txrx_radio_device_get(subghz->txrx) !=
          SubGhzRadioDeviceTypeInternal) ||
         subghz_wardriving_txrx_radio_device_is_external_connected(
             subghz->txrx, SUBGHZ_DEVICE_CC1101_EXT_NAME)) ?
            RADIO_DEVICE_COUNT :
            1;
    subghz_row_add(
        subghz,
        "Module",
        devices,
        subghz_settings_radio_set_device,
        subghz_wardriving_txrx_radio_device_get(subghz->txrx),
        radio_device_text);

    subghz_row_add(
        subghz,
        "TX Power",
        SUBGHZ_TX_POWER_COUNT,
        subghz_settings_radio_set_tx_power,
        subghz->last_settings->tx_power,
        tx_power_text);

    subghz_row_add_switch(subghz, "Protocol Names", &subghz->last_settings->protocol_file_names);

    const uint8_t counters = furi_hal_rtc_is_flag_set(FuriHalRtcFlagDebug) ? DEBUG_COUNTER_COUNT :
                                                                             3;
    const uint8_t counter =
        value_index_int32(furi_hal_subghz_get_rolling_counter_mult(), debug_counter_val, counters);
    furi_hal_subghz_set_rolling_counter_mult(debug_counter_val[counter]);
    subghz_row_add(
        subghz,
        "Counter Incr.",
        counters,
        subghz_settings_radio_set_debug_counter,
        counter,
        debug_counter_text);
}
