#include "subghz_wardriving_settings.h"
#include <lib/toolbox/value_index.h>

#define NOT_USED "Not used in\nthis source"

enum {
    SubGhzGpsSettingSource,
    SubGhzGpsSettingBaudrate,
    SubGhzGpsSettingPins,
};

// index == SubGhzGpsProtocol
static const char* const source_text[SubGhzGpsProtocolCount] = {"OFF", "Phone", "NMEA", "Ubox"};

// index == SubGhzGpsPins
static const char* const pins_text[SubGhzGpsPinsCount] = {"13,14", "15,16"};

static void subghz_settings_gps_lock_rows(SubGhz* subghz) {
    const bool wired = subghz_gps_is_wired(subghz->last_settings->gps_protocol);
    variable_item_set_locked(
        variable_item_list_get(subghz->variable_item_list, SubGhzGpsSettingBaudrate),
        !wired,
        NOT_USED);
    variable_item_set_locked(
        variable_item_list_get(subghz->variable_item_list, SubGhzGpsSettingPins),
        !wired,
        NOT_USED);
}

static void subghz_settings_gps_show_baudrate(VariableItem* item, uint8_t index) {
    char text[8];
    snprintf(text, sizeof(text), "%lu", subghz_gps_baudrates[index]);
    variable_item_set_current_value_text(item, text);
}

static void subghz_settings_gps_set_source(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, source_text[index]);
    subghz->last_settings->gps_protocol = index;
    subghz_settings_gps_lock_rows(subghz);
}

static void subghz_settings_gps_set_baudrate(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    subghz_settings_gps_show_baudrate(item, index);
    subghz->last_settings->gps_baudrate = subghz_gps_baudrates[index];
}

static void subghz_settings_gps_set_pins(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, pins_text[index]);
    subghz->last_settings->gps_pins = index;
}

void subghz_settings_gps(SubGhz* subghz) {
    subghz_row_add(
        subghz,
        "Source",
        COUNT_OF(source_text),
        subghz_settings_gps_set_source,
        subghz->last_settings->gps_protocol,
        source_text);

    const uint8_t baudrate = value_index_uint32(
        subghz->last_settings->gps_baudrate, subghz_gps_baudrates, SUBGHZ_GPS_BAUDRATE_COUNT);
    subghz_settings_gps_show_baudrate(
        subghz_row_add(
            subghz,
            "Baud Rate",
            SUBGHZ_GPS_BAUDRATE_COUNT,
            subghz_settings_gps_set_baudrate,
            baudrate,
            NULL),
        baudrate);

    subghz_row_add(
        subghz,
        "Pins",
        SubGhzGpsPinsCount,
        subghz_settings_gps_set_pins,
        subghz->last_settings->gps_pins,
        pins_text);

    subghz_settings_gps_lock_rows(subghz);
}
