#include <furi.h>
#include <furi_hal.h>
#include <flipper_application/api_hashtable/api_hashtable.h>
#include <flipper_application/api_hashtable/compilesort.hpp>

extern "C" {
#include "../subghz_wardriving_i.h"
}

// The build does not notice if a function that the plugin calls is missing here
static constexpr auto subghz_wardriving_api_table = sort(create_array_t<sym_entry>(
    API_METHOD(subghz_bin_raw_is_on, bool, (SubGhz*)),
    API_METHOD(subghz_format_frequency, void, (uint32_t, char*, size_t)),
    API_METHOD(subghz_rx_restart, void, (SubGhz*)),
    API_METHOD(subghz_wardriving_history_get_unsaved, uint16_t, (SubGhzHistory*)),
    API_METHOD(subghz_wardriving_history_remove_duplicates, void, (SubGhzHistory*)),
    API_METHOD(subghz_wardriving_history_reset, void, (SubGhzHistory*)),
    API_METHOD(subghz_wardriving_txrx_get_setting, SubGhzSetting*, (SubGhzWarDrivingTxRx*)),
    API_METHOD(
        subghz_wardriving_txrx_hopper_set_state,
        void,
        (SubGhzWarDrivingTxRx*, SubGhzHopperState)),
    API_METHOD(
        subghz_wardriving_txrx_radio_device_get,
        SubGhzRadioDeviceType,
        (SubGhzWarDrivingTxRx*)),
    API_METHOD(
        subghz_wardriving_txrx_radio_device_is_external_connected,
        bool,
        (SubGhzWarDrivingTxRx*, const char*)),
    API_METHOD(
        subghz_wardriving_txrx_radio_device_set,
        SubGhzRadioDeviceType,
        (SubGhzWarDrivingTxRx*, SubGhzRadioDeviceType)),
    API_VARIABLE(subghz_gps_baudrates, const uint32_t[SUBGHZ_GPS_BAUDRATE_COUNT])));

static_assert(
    !has_hash_collisions(subghz_wardriving_api_table),
    "Detected API method hash collision!");

constexpr HashtableApiInterface subghz_wardriving_hashtable_api_interface{
    {
        .api_version_major = 0,
        .api_version_minor = 0,
        .resolver_callback = &elf_resolve_from_hashtable,
    },
    subghz_wardriving_api_table.cbegin(),
    subghz_wardriving_api_table.cend(),
};

extern "C" const ElfApiInterface* const subghz_wardriving_api_interface =
    &subghz_wardriving_hashtable_api_interface;
