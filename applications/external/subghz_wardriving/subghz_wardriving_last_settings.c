#include "subghz_wardriving_last_settings.h"
#include "subghz_wardriving_i.h"
#include <float_tools.h>
#include <lib/toolbox/value_index.h>

#define TAG "SubGhzWarDrivingLastSettings"

#define SUBGHZ_LAST_SETTING_FILE_TYPE    "Flipper SubGhz Last Setting File"
#define SUBGHZ_LAST_SETTING_FILE_VERSION 3
#define SUBGHZ_LAST_SETTINGS_PATH        APP_DATA_PATH("subghz_wardriving_last.settings")

#define GPS_PROTOCOL_UNSET UINT32_MAX

typedef enum {
    FieldTypeBool,
    FieldTypeUint32,
    FieldTypeFloat,
} FieldType;

typedef struct {
    const char* key;
    uint8_t type;
    uint8_t offset;
} Field;

#define FIELD(key, name)                 \
    {key,                                \
     _Generic(                           \
         ((SubGhzLastSettings*)0)->name, \
         bool: FieldTypeBool,            \
         uint32_t: FieldTypeUint32,      \
         float: FieldTypeFloat),         \
     offsetof(SubGhzLastSettings, name)}

// In the order of the file. New ones go to the end
static const Field fields[] = {
    FIELD("Frequency", frequency),
    FIELD("Preset", preset_index), // AKA Modulation
    FIELD("ProtocolNames", protocol_file_names),
    FIELD("Hopping", enable_hopping),
    FIELD("IgnoreList", ignore_list_on),
    FIELD("Filter", filter),
    FIELD("RSSI", rssi),
    FIELD("DelOldSignals", delete_old_signals),
    FIELD("GpsBaudrate", gps_baudrate),
    FIELD("RemoveDuplicates", remove_duplicates),
    FIELD("Repeater", repeater_state),
    FIELD("Sound", enable_sound),
    FIELD("Autosave", autosave),
    FIELD("HoppingThreshold", hopping_threshold),
    FIELD("TXPower", tx_power),
    FIELD("GpsProtocol", gps_protocol),
    FIELD("GpsPins", gps_pins),
};

static bool field_read(FlipperFormat* file, const Field* field, SubGhzLastSettings* instance) {
    void* value = (uint8_t*)instance + field->offset;
    switch(field->type) {
    case FieldTypeBool:
        return flipper_format_read_bool(file, field->key, value, 1);
    case FieldTypeUint32:
        return flipper_format_read_uint32(file, field->key, value, 1);
    default:
        return flipper_format_read_float(file, field->key, value, 1);
    }
}

static bool
    field_write(FlipperFormat* file, const Field* field, const SubGhzLastSettings* instance) {
    const void* value = (const uint8_t*)instance + field->offset;
    switch(field->type) {
    case FieldTypeBool:
        return flipper_format_write_bool(file, field->key, value, 1);
    case FieldTypeUint32:
        return flipper_format_write_uint32(file, field->key, value, 1);
    default:
        return flipper_format_write_float(file, field->key, value, 1);
    }
}

SubGhzLastSettings* subghz_wardriving_last_settings_alloc(void) {
    SubGhzLastSettings* instance = malloc(sizeof(SubGhzLastSettings));
    return instance;
}

void subghz_wardriving_last_settings_free(SubGhzLastSettings* instance) {
    furi_assert(instance);
    free(instance);
}

void subghz_wardriving_last_settings_load(SubGhzLastSettings* instance, size_t preset_count) {
    furi_assert(instance);

    // Default values (all others set to 0, if read from file fails these are used)
    instance->frequency = SUBGHZ_LAST_SETTING_DEFAULT_FREQUENCY;
    instance->preset_index = SUBGHZ_LAST_SETTING_DEFAULT_PRESET;

    // See bin_raw_value in settings/subghz_wardriving_settings_config.c
    instance->filter = SubGhzProtocolFlag_Decodable;
    instance->rssi = SUBGHZ_RAW_THRESHOLD_MIN;
    instance->hopping_threshold = -90.0f;
    instance->gps_protocol = GPS_PROTOCOL_UNSET;
    instance->gps_pins = SubGhzGpsPinsUsart;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* fff_data_file = flipper_format_file_alloc(storage);

    FuriString* temp_str = furi_string_alloc();
    uint32_t config_version = 0;

    if(FSE_OK == storage_sd_status(storage) &&
       flipper_format_file_open_existing(fff_data_file, SUBGHZ_LAST_SETTINGS_PATH)) {
        do {
            if(!flipper_format_read_header(fff_data_file, temp_str, &config_version)) break;
            if((strcmp(furi_string_get_cstr(temp_str), SUBGHZ_LAST_SETTING_FILE_TYPE) != 0) ||
               (config_version != SUBGHZ_LAST_SETTING_FILE_VERSION)) {
                break;
            }

            for(size_t i = 0; i < COUNT_OF(fields); i++) {
                // A missing one has read to the end of the file
                if(!field_read(fff_data_file, &fields[i], instance)) {
                    flipper_format_rewind(fff_data_file);
                }
            }
        } while(0);
    } else {
        FURI_LOG_E(TAG, "Error open file %s", SUBGHZ_LAST_SETTINGS_PATH);
    }

    furi_string_free(temp_str);

    flipper_format_file_close(fff_data_file);
    flipper_format_free(fff_data_file);
    furi_record_close(RECORD_STORAGE);

    if(instance->frequency == 0 || !furi_hal_subghz_is_frequency_valid(instance->frequency)) {
        instance->frequency = SUBGHZ_LAST_SETTING_DEFAULT_FREQUENCY;
    }

    // Older versions had only the speed, and 0 stood for no GPS
    if(instance->gps_protocol == GPS_PROTOCOL_UNSET) {
        instance->gps_protocol = instance->gps_baudrate ? SubGhzGpsProtocolNmea :
                                                          SubGhzGpsProtocolOff;
    }
    if(instance->gps_protocol >= SubGhzGpsProtocolCount) {
        instance->gps_protocol = SubGhzGpsProtocolOff;
    }
    const size_t baudrate = value_index_uint32(
        instance->gps_baudrate, subghz_gps_baudrates, SUBGHZ_GPS_BAUDRATE_COUNT);
    if(subghz_gps_baudrates[baudrate] != instance->gps_baudrate) {
        instance->gps_baudrate = SUBGHZ_GPS_BAUDRATE_DEFAULT;
    }
    if(instance->gps_pins >= SubGhzGpsPinsCount) {
        instance->gps_pins = SubGhzGpsPinsUsart;
    }
    if(instance->tx_power >= SUBGHZ_TX_POWER_COUNT) instance->tx_power = 0;
    if(instance->repeater_state >= SubGhzRepeaterStateCount) {
        instance->repeater_state = SubGhzRepeaterStateOff;
    }

    if(float_is_equal(instance->rssi, 0)) instance->rssi = SUBGHZ_RAW_THRESHOLD_MIN;

    if(instance->preset_index > (uint32_t)preset_count - 1) {
        instance->preset_index = SUBGHZ_LAST_SETTING_DEFAULT_PRESET;
    }
}

bool subghz_wardriving_last_settings_save(SubGhzLastSettings* instance) {
    furi_assert(instance);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);

    bool saved = (storage_sd_status(storage) == FSE_OK) &&
                 flipper_format_file_open_always(file, SUBGHZ_LAST_SETTINGS_PATH) &&
                 flipper_format_write_header_cstr(
                     file, SUBGHZ_LAST_SETTING_FILE_TYPE, SUBGHZ_LAST_SETTING_FILE_VERSION);
    for(size_t i = 0; saved && (i < COUNT_OF(fields)); i++) {
        saved = field_write(file, &fields[i], instance);
    }
    // Closing writes what is left, so a full card can show only here
    if(!flipper_format_file_close(file)) saved = false;

    if(!saved) {
        FURI_LOG_E(TAG, "Error save file %s", SUBGHZ_LAST_SETTINGS_PATH);
    }

    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);

    return saved;
}
