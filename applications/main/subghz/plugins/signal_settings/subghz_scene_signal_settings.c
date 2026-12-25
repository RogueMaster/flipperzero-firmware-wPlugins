#include <subghz/subghz_i.h>
#include <subghz/helpers/subghz_txrx_i.h>
#include "subghz/types.h"
#include <subghz/helpers/subghz_custom_event.h>
#include <lib/toolbox/value_index.h>
#include <machine/endian.h>
#include <toolbox/path.h>
#include <toolbox/strint.h>
#include <lib/subghz/blocks/generic.h>

#define TAG "SubGhzSceneSignalSettings"

enum {
    SignalSettingsIndexCounterMode = 0,
    SignalSettingsIndexEditCounter,
    SignalSettingsIndexEditButton,
    SignalSettingsIndexFrequency,
    SignalSettingsIndexModulation,
};

static uint32_t counter_mode = 0xff;
static uint32_t counter32 = 0x0;
static uint16_t counter16 = 0x0;
static uint8_t cnt_byte_count = 0;
static uint8_t* cnt_byte_ptr = NULL;

static uint8_t button = 0x0;
static uint8_t btn_byte_count = 1;
static uint8_t* btn_byte_ptr = NULL;
static bool btn_f_is_programming = false;

static uint8_t submenu_called = 0;
static bool byte_input_open = false;
static bool freq_input_open = false;

static uint32_t edited_frequency = 0;

static uint8_t preset_index_initial = 0;
static uint8_t preset_index_selected = 0;
static bool preset_dirty = false;

#define COUNTER_MODE_COUNT 11
static const char* const counter_mode_text[COUNTER_MODE_COUNT] = {
    "System",
    "Mode 1",
    "Mode 2",
    "Mode 3",
    "Mode 4",
    "Mode 5",
    "Mode 6",
    "Mode 7",
    "Mode 8",
    "Mode 9",
    "Mode 10",
};

static const int32_t counter_mode_value[COUNTER_MODE_COUNT] = {
    0,
    1,
    2,
    3,
    4,
    5,
    6,
    7,
    8,
    9,
    10,
};

typedef struct {
    char* name;
    uint8_t mode_count;
} Protocols;

// List of protocols names and appropriate CounterMode counts
static const Protocols protocols[] = {
    {"Nice FloR-S", 3},
    {"CAME Atomo", 4},
    {"Alutech AT-4N", 3},
    {"KeeLoq", 11},
    {"Phoenix_V2", 3},
};

#define PROTOCOLS_COUNT (sizeof(protocols) / sizeof(Protocols))

static void subghz_scene_signal_settings_format_freq(char* buf, size_t size, uint32_t freq) {
    snprintf(buf, size, "%lu.%03lu", freq / 1000000UL, (freq % 1000000UL) / 1000UL);
}

static const char* subghz_scene_signal_settings_preset_to_str(const char* preset_name) {
    if(!strcmp(preset_name, "AM270")) {
        return "FuriHalSubGhzPresetOok270Async";
    } else if(!strcmp(preset_name, "AM650")) {
        return "FuriHalSubGhzPresetOok650Async";
    } else if(!strcmp(preset_name, "FM238")) {
        return "FuriHalSubGhzPreset2FSKDev238Async";
    } else if(!strcmp(preset_name, "FM12K")) {
        return "FuriHalSubGhzPreset2FSKDev12KAsync";
    } else if(!strcmp(preset_name, "FM476")) {
        return "FuriHalSubGhzPreset2FSKDev476Async";
    }
    return "FuriHalSubGhzPresetCustom";
}

static uint8_t subghz_scene_signal_settings_find_preset_index(
    SubGhzSetting* setting,
    const SubGhzRadioPreset* preset) {
    const char* name = furi_string_get_cstr(preset->name);
    const size_t count = subghz_setting_get_preset_count(setting);

    // If the file loaded a custom preset, match its bytes against loaded setting_user presets
    if(!strcmp(name, "CUSTOM") && preset->data && preset->data_size > 0) {
        for(size_t i = 0; i < count; i++) {
            if(!strcmp(subghz_setting_get_preset_name(setting, i), "CUSTOM")) continue;
            if(subghz_setting_get_preset_data_size(setting, i) == preset->data_size &&
               memcmp(
                   subghz_setting_get_preset_data(setting, i), preset->data, preset->data_size) ==
                   0) {
                return (uint8_t)i;
            }
        }
    }

    int idx = subghz_setting_get_inx_preset_by_name(setting, name);
    return (idx >= 0) ? (uint8_t)idx : 0;
}

static bool subghz_scene_signal_settings_write_preset(SubGhz* subghz, FlipperFormat* file) {
    SubGhzSetting* setting = subghz_txrx_get_setting(subghz->txrx);
    const char* name = subghz_setting_get_preset_name(setting, preset_index_selected);
    const char* preset = subghz_scene_signal_settings_preset_to_str(name);

    const char* const custom_keys[] = {"Custom_preset_module", "Custom_preset_data"};
    for(size_t i = 0; i < COUNT_OF(custom_keys); i++) {
        if(!flipper_format_rewind(file)) return false;
        if(flipper_format_key_exist(file, custom_keys[i]) &&
           (!flipper_format_rewind(file) || !flipper_format_delete_key(file, custom_keys[i]))) {
            return false;
        }
    }

    if(!flipper_format_rewind(file)) return false;
    if(strcmp(preset, "FuriHalSubGhzPresetCustom") != 0) {
        return flipper_format_insert_or_update_string_cstr(file, "Preset", preset);
    }

    const uint8_t* data = subghz_setting_get_preset_data(setting, preset_index_selected);
    const size_t size = subghz_setting_get_preset_data_size(setting, preset_index_selected);
    if(!data || size == 0) return false;

    // Keep custom preset keys adjacent to Preset for the loader's forward pass.
    FuriString* block = furi_string_alloc_set_str(
        "FuriHalSubGhzPresetCustom\nCustom_preset_module: CC1101\nCustom_preset_data:");
    for(size_t i = 0; i < size; i++) {
        furi_string_cat_printf(block, " %02X", data[i]);
    }
    const bool written = flipper_format_insert_or_update_string(file, "Preset", block);
    furi_string_free(block);
    return written;
}

static bool subghz_scene_signal_settings_save(SubGhz* subghz, uint32_t frequency) {
    if(frequency == subghz->txrx->preset->frequency) frequency = 0;
    if(!frequency && !preset_dirty) return true;
    if(frequency &&
       (!subghz_txrx_radio_device_is_frequency_valid(subghz->txrx, frequency) ||
        subghz_txrx_radio_device_check_tx(subghz->txrx, frequency) != SubGhzTxAllowed)) {
        return false;
    }

    FuriString* path_copy = furi_string_alloc_set_str(furi_string_get_cstr(subghz->file_path));
    const char* path = furi_string_get_cstr(path_copy);
    FuriString* directory = furi_string_alloc();
    path_extract_dirname(path, directory);
    const unsigned long suffix = furi_hal_random_get();
    FuriString* stage =
        furi_string_alloc_printf("%s/rm-%08lx.tmp", furi_string_get_cstr(directory), suffix);
    FuriString* backup =
        furi_string_alloc_printf("%s/rm-%08lx.bak", furi_string_get_cstr(directory), suffix);
    const char* stage_path = furi_string_get_cstr(stage);
    const char* backup_path = furi_string_get_cstr(backup);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool have_stage = false;
    bool saved = false;
    do {
        // Stage edits beside the signal so both renames stay on the same filesystem.
        FileInfo original;
        FileInfo staged;
        if(storage_common_stat(storage, path, &original) != FSE_OK ||
           storage_common_stat(storage, stage_path, NULL) != FSE_NOT_EXIST ||
           storage_common_stat(storage, backup_path, NULL) != FSE_NOT_EXIST) {
            break;
        }

        FS_Error copied = storage_common_copy(storage, path, stage_path);
        have_stage = copied != FSE_EXIST;
        if(copied != FSE_OK || storage_common_stat(storage, stage_path, &staged) != FSE_OK ||
           staged.size != original.size) {
            break;
        }

        FlipperFormat* file = flipper_format_file_alloc(storage);
        bool updated = flipper_format_file_open_existing(file, stage_path);
        if(updated) {
            if(frequency) {
                updated = flipper_format_update_uint32(file, "Frequency", &frequency, 1);
            }
            if(updated && preset_dirty) {
                updated = subghz_scene_signal_settings_write_preset(subghz, file);
            }
            updated = flipper_format_file_close(file) && updated;
        }
        flipper_format_free(file);
        if(!updated || storage_common_rename_safe(storage, path, backup_path) != FSE_OK) {
            break;
        }

        const bool installed = storage_common_rename_safe(storage, stage_path, path) == FSE_OK;
        if(installed) have_stage = false;
        if(installed && subghz_key_load(subghz, path, false)) {
            saved = true;
            preset_index_initial = preset_index_selected;
            preset_dirty = false;
            if(storage_common_remove(storage, backup_path) != FSE_OK) {
                FURI_LOG_W(TAG, "Signal backup remains at %s", backup_path);
            }
        } else if(
            (!installed || storage_common_remove(storage, path) == FSE_OK) &&
            storage_common_rename_safe(storage, backup_path, path) == FSE_OK) {
            if(installed && !subghz_key_load(subghz, path, false)) {
                FURI_LOG_E(TAG, "Could not reload restored signal %s", path);
            }
        } else {
            FURI_LOG_E(TAG, "Restore signal from %s", backup_path);
        }
    } while(false);

    if(have_stage) storage_common_remove(storage, stage_path);
    if(!saved) FURI_LOG_E(TAG, "Could not save signal settings for %s", path);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(backup);
    furi_string_free(stage);
    furi_string_free(directory);
    furi_string_free(path_copy);
    return saved;
}

static bool subghz_scene_signal_settings_save_or_report(SubGhz* subghz, uint32_t frequency) {
    if(subghz_scene_signal_settings_save(subghz, frequency)) return true;

    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Save Failed", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(
        message, "Could not save\nsignal settings.", 64, 33, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(subghz->dialogs, message);
    dialog_message_free(message);
    return false;
}

static void subghz_scene_signal_settings_counter_mode_changed(VariableItem* item) {
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, counter_mode_text[index]);
    counter_mode = counter_mode_value[index];

    SubGhz* subghz = variable_item_get_context(item);
    const char* file_path = furi_string_get_cstr(subghz->file_path);

    furi_assert(subghz);
    furi_assert(file_path);

    if(!subghz_scene_signal_settings_save_or_report(subghz, 0)) {
        return;
    }

    // update file every time when we change mode
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* fff_data_file = flipper_format_file_alloc(storage);

    // check is the file available for update/insert CounterMode value
    if(flipper_format_file_open_existing(fff_data_file, file_path)) {
        if(flipper_format_insert_or_update_uint32(fff_data_file, "CounterMode", &counter_mode, 1)) {
            FURI_LOG_D(TAG, "Successfully updated/inserted CounterMode value %li", counter_mode);
        } else {
            FURI_LOG_E(TAG, "Error update/insert CounterMode value");
        }
    } else {
        FURI_LOG_E(TAG, "Error open file %s for writing", file_path);
    }

    flipper_format_file_close(fff_data_file);
    flipper_format_free(fff_data_file);
    furi_record_close(RECORD_STORAGE);

    // we need to reload file after editing it
    if(subghz_key_load(subghz, file_path, false)) {
        FURI_LOG_D(TAG, "Subghz file was successfully reloaded");
    } else {
        FURI_LOG_E(TAG, "Error reloading subghz file");
    }
}

static void subghz_scene_signal_settings_modulation_changed(VariableItem* item) {
    SubGhz* subghz = variable_item_get_context(item);
    SubGhzSetting* setting = subghz_txrx_get_setting(subghz->txrx);
    uint8_t index = variable_item_get_current_value_index(item);

    variable_item_set_current_value_text(item, subghz_setting_get_preset_name(setting, index));
    preset_index_selected = index;
    preset_dirty = (preset_index_selected != preset_index_initial);
}

static void subghz_scene_signal_settings_byte_input_callback(void* context) {
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventByteInputDone);
}

static bool subghz_scene_signal_settings_freq_validator(
    int32_t value_khz,
    FuriString* error,
    void* context) {
    SubGhz* subghz = context;
    const uint32_t frequency = (uint32_t)value_khz * 1000UL;
    if(subghz_txrx_radio_device_is_frequency_valid(subghz->txrx, frequency) &&
       subghz_txrx_radio_device_check_tx(subghz->txrx, frequency) == SubGhzTxAllowed) {
        return true;
    }
    furi_string_set(error, "Frequency not allowed\nfor this radio");
    return false;
}

static void subghz_scene_signal_settings_freq_input_callback(void* context, int32_t value_khz) {
    SubGhz* subghz = context;
    edited_frequency = (uint32_t)value_khz * 1000UL;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventWheelInputDone);
}

// Makers with a programming mode in keeloq.c, keep in sync. Matched in the decoder text
static bool subghz_scene_signal_settings_is_f_programming(const FuriString* text) {
    static const char* const names[] = {"MF:BFT", "MF:Aprimatic", "MF:Dea_Mio", "MF:Erreka"};
    for(size_t i = 0; i < COUNT_OF(names); i++) {
        if(furi_string_search_str(text, names[i], 0) != FURI_STRING_FAILURE) return true;
    }
    return false;
}

static void subghz_scene_signal_settings_show_f_refused(SubGhz* subghz) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Programming button", 63, 3, AlignCenter, AlignTop);
    dialog_message_set_text(
        message,
        "F can't be set here.\nSend it with an arrow\nin Emulate.",
        63,
        32,
        AlignCenter,
        AlignCenter);
    dialog_message_set_buttons(message, "Back", NULL, NULL);
    dialog_message_show(subghz->dialogs, message);
    dialog_message_free(message);
}

static void subghz_scene_signal_settings_open_byte_input(
    SubGhz* subghz,
    const char* field,
    uint8_t length_bit,
    uint8_t* bytes,
    uint8_t byte_count) {
    subghz_scene_signal_settings_save_preset(subghz);
    byte_input_open = true;

    char header[32];
    snprintf(header, sizeof(header), "Enter %u-bits %s in HEX", length_bit, field);
    byte_input_set_header_text(subghz->byte_input, header);
    byte_input_set_result_callback(
        subghz->byte_input,
        subghz_scene_signal_settings_byte_input_callback,
        NULL,
        subghz,
        bytes,
        byte_count);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdByteInput);
}

static void
    subghz_scene_signal_settings_variable_item_list_enter_callback(void* context, uint32_t index) {
    SubGhz* subghz = context;

    // when we click OK on "Edit counter" item
    if(index == SignalSettingsIndexEditCounter && cnt_byte_ptr && cnt_byte_count > 0) {
        if(!subghz_scene_signal_settings_save_or_report(subghz, 0)) return;
        submenu_called = 1;
        subghz_scene_signal_settings_open_byte_input(
            subghz,
            "counter",
            subghz_block_generic_global.cnt_length_bit,
            cnt_byte_ptr,
            cnt_byte_count);
    }
    // when we click OK on "Edit button" item
    if(index == SignalSettingsIndexEditButton && btn_byte_ptr) {
        if(!subghz_scene_signal_settings_save_or_report(subghz, 0)) return;
        submenu_called = 2;
        subghz_scene_signal_settings_open_byte_input(
            subghz,
            "button",
            subghz_block_generic_global.btn_length_bit,
            btn_byte_ptr,
            btn_byte_count);
    }
    // when we click OK on "Frequency" item
    if(index == SignalSettingsIndexFrequency) {
        const uint32_t cur_hz = subghz->txrx->preset->frequency;
        const int32_t cur_khz = cur_hz ? (int32_t)((cur_hz + 500UL) / 1000UL) : 433920;

        freq_input_open = true;
        wheel_input_reset(subghz->wheel_input);
        wheel_input_set_header_text(subghz->wheel_input, "Edit Frequency");
        wheel_input_set_format(subghz->wheel_input, 6, 3, "MHz");
        wheel_input_set_validator(
            subghz->wheel_input, subghz_scene_signal_settings_freq_validator, subghz);
        wheel_input_set_result_callback(
            subghz->wheel_input,
            subghz_scene_signal_settings_freq_input_callback,
            subghz,
            cur_khz,
            0,
            999999);
        view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdWheelInput);
    }
}

void subghz_scene_signal_settings_on_enter(void* context) {
    SubGhz* subghz = context;

    // ### Counter mode section ###

    // When we open saved file we do some check and fill up subghz->file_path.
    // So now we use it to check is there CounterMode in file or not
    const char* file_path = furi_string_get_cstr(subghz->file_path);

    furi_assert(subghz);
    furi_assert(file_path);

    cnt_byte_ptr = NULL;
    cnt_byte_count = 0;
    btn_byte_ptr = NULL;
    submenu_called = 0;
    byte_input_open = false;
    freq_input_open = false;
    preset_dirty = false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* fff_data_file = flipper_format_file_alloc(storage);
    FuriString* tmp_text = furi_string_alloc_set_str("");

    uint32_t tmp_counter_mode = 0;
    counter_mode = 0xff;
    uint8_t mode_count = 1;

    // Open file and check is it contains allowed protocols and CounterMode variable - if not then CounterMode will stay 0xff
    // if file contain allowed protocol but not contain CounterMode value then setup default CounterMode value = 0 and available CounterMode count for this protocol
    // if file contain CounterMode value then load it
    if(!flipper_format_file_open_existing(fff_data_file, file_path)) {
        FURI_LOG_E(TAG, "Error open file %s", file_path);
    } else {
        flipper_format_read_string(fff_data_file, "Protocol", tmp_text);
        // compare available protocols names, load CounterMode value from file and setup variable_item_list values_count
        for(uint8_t i = 0; i < PROTOCOLS_COUNT; i++) {
            if(!strcmp(furi_string_get_cstr(tmp_text), protocols[i].name)) {
                mode_count = protocols[i].mode_count;
                if(flipper_format_read_uint32(fff_data_file, "CounterMode", &tmp_counter_mode, 1)) {
                    counter_mode = (uint8_t)tmp_counter_mode;
                } else {
                    counter_mode = 0;
                }
            }
        }
    }
    FURI_LOG_D(TAG, "Loaded CounterMode value %li", counter_mode);

    flipper_format_file_close(fff_data_file);
    flipper_format_free(fff_data_file);
    furi_record_close(RECORD_STORAGE);

    bool counter_not_available = true;
    bool button_not_available = true;

    //Create and Enable/Disable variable_item_list depending on current values
    VariableItemList* variable_item_list = subghz->variable_item_list;
    int32_t value_index;
    VariableItem* item;

    variable_item_list_set_enter_callback(
        variable_item_list,
        subghz_scene_signal_settings_variable_item_list_enter_callback,
        subghz);

    item = variable_item_list_add(
        variable_item_list,
        "Counter Mode",
        mode_count,
        subghz_scene_signal_settings_counter_mode_changed,
        subghz);
    value_index = value_index_int32(counter_mode, counter_mode_value, mode_count);
    variable_item_set_current_value_index(item, value_index);
    variable_item_set_current_value_text(item, counter_mode_text[value_index]);
    variable_item_set_locked(item, (counter_mode == 0xff), "Not available\nfor this\nprotocol !");

    subghz_block_generic_global.cnt_is_available = false;
    subghz_block_generic_global.btn_is_available = false;

    SubGhzProtocolDecoderBase* decoder = subghz->txrx->decoder_result;

    // deserialize and decode loaded subghz file and push data to subghz_block_generic_global variable
    if(decoder && subghz_protocol_decoder_base_deserialize(decoder, subghz->txrx->fff_data) ==
                      SubGhzProtocolStatusOk) {
        subghz_protocol_decoder_base_get_string(decoder, tmp_text);
    } else {
        FURI_LOG_E(TAG, "Cant deserialize this subghz file");
    }
    btn_f_is_programming = subghz_scene_signal_settings_is_f_programming(tmp_text);

    // ### Counter edit section ###

    if(!subghz_block_generic_global.cnt_is_available) {
        counter_mode = 0xff;
        furi_string_set_str(tmp_text, "---");
        FURI_LOG_D(TAG, "Counter mode and edit not available for this protocol");
    } else {
        counter_not_available = false;

        // Check is there byte_count more than 2 hex bytes long or not
        // To show hex value we must correct revert bytes for ByteInput view with __bswapXX
        if(subghz_block_generic_global.cnt_length_bit > 16) {
            counter32 = subghz_block_generic_global.current_cnt;
            furi_string_printf(tmp_text, "%lX", counter32);
            counter32 = __bswap32(counter32);
            cnt_byte_ptr = (uint8_t*)&counter32;
            cnt_byte_count = 4;
        } else {
            counter16 = subghz_block_generic_global.current_cnt;
            furi_string_printf(tmp_text, "%X", counter16);
            counter16 = __bswap16(counter16);
            cnt_byte_ptr = (uint8_t*)&counter16;
            cnt_byte_count = 2;
        }
    }

    item = variable_item_list_add(variable_item_list, "Edit Counter", 1, NULL, subghz);
    variable_item_set_current_value_index(item, 0);
    variable_item_set_current_value_text(item, furi_string_get_cstr(tmp_text));
    variable_item_set_locked(item, (counter_not_available), "Not available\nfor this\nprotocol !");

    // ### Button edit section ###

    if(!subghz_block_generic_global.btn_is_available) {
        furi_string_set_str(tmp_text, "---");
        FURI_LOG_D(TAG, "Button edit not available for this protocol");
    } else {
        button_not_available = false;
        button = subghz_block_generic_global.current_btn;
        furi_string_printf(tmp_text, "%X", button);
        btn_byte_ptr = (uint8_t*)&button;
    }

    item = variable_item_list_add(variable_item_list, "Edit Button", 1, NULL, subghz);
    variable_item_set_current_value_index(item, 0);
    variable_item_set_current_value_text(item, furi_string_get_cstr(tmp_text));
    variable_item_set_locked(item, (button_not_available), "Not available\nfor this\nprotocol !");

    // ### Frequency edit section ###

    char freq_buf[12] = {0};
    subghz_scene_signal_settings_format_freq(
        freq_buf, sizeof(freq_buf), subghz->txrx->preset->frequency);
    item = variable_item_list_add(variable_item_list, "Edit Frequency", 1, NULL, subghz);
    variable_item_set_current_value_index(item, 0);
    variable_item_set_current_value_text(item, freq_buf);

    // ### Modulation edit section ###

    SubGhzSetting* setting = subghz_txrx_get_setting(subghz->txrx);
    size_t preset_count = subghz_setting_get_preset_count(setting);
    preset_index_initial =
        subghz_scene_signal_settings_find_preset_index(setting, subghz->txrx->preset);
    preset_index_selected = preset_index_initial;

    item = variable_item_list_add(
        variable_item_list,
        "Modulation",
        preset_count,
        subghz_scene_signal_settings_modulation_changed,
        subghz);
    variable_item_set_current_value_index(item, preset_index_selected);
    variable_item_set_current_value_text(
        item, subghz_setting_get_preset_name(setting, preset_index_selected));

    furi_string_free(tmp_text);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
}

bool subghz_scene_signal_settings_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubGhzCustomEventByteInputDone) {
            // The programming frame would replace the rolling code in the file
            if(submenu_called == 2 && btn_f_is_programming && (button & 0xF) == 0xF) {
                subghz_scene_signal_settings_show_f_refused(subghz);
                return true;
            }
            byte_input_open = false;

            // With multiplier 0 an edited counter is taken with OFEX too, and a new button keeps the counter
            const int32_t tmp_counter = furi_hal_subghz_get_rolling_counter_mult();
            furi_hal_subghz_set_rolling_counter_mult(0);

            switch(submenu_called) {
            // edit counter
            case 1:
                switch(cnt_byte_count) {
                case 2:
                    // set new cnt value and override_flag to global variable and call transmit to generate and save subghz signal
                    counter16 = __bswap16(counter16);
                    subghz_block_generic_global_counter_override_set(counter16);
                    subghz_tx_start(subghz, subghz->txrx->fff_data);
                    subghz_txrx_stop(subghz->txrx);
                    break;
                case 4:
                    // the same for 32 bit Counter
                    counter32 = __bswap32(counter32);
                    subghz_block_generic_global_counter_override_set(counter32);
                    subghz_tx_start(subghz, subghz->txrx->fff_data);
                    subghz_txrx_stop(subghz->txrx);
                    break;
                default:
                    break;
                }
                break;
            // edit button
            case 2: {
                subghz_block_generic_global_button_override_set(button);
                bool sent = subghz_tx_start(subghz, subghz->txrx->fff_data);
                subghz_txrx_stop(subghz->txrx);

                // The encoder writes the new button into fff_data, but the save-back
                // on TX stop only runs for dynamic protocols, where a rolling counter
                // has to be kept. A static protocol has no counter to keep, so nothing
                // flushed the buffer: the new button went on the air once and the file
                // kept the old one. Flush it here for those protocols.
                // Not when the send was refused (frequency outside the TX range, no
                // memory): nothing was transmitted and the user saw the error, so the
                // file is left alone.
                if(sent &&
                   subghz->txrx->decoder_result->protocol->type != SubGhzProtocolTypeDynamic) {
                    subghz_save_to_file(subghz);
                }
                break;
            }

            default:
                break;
            }

            furi_hal_subghz_set_rolling_counter_mult(tmp_counter);
            // A failed send leaves the edit pending, it must not reach another signal
            subghz_block_generic_global_reset(NULL);

            scene_manager_previous_scene(subghz->scene_manager);
            return true;
        } else if(event.event == SubGhzCustomEventWheelInputDone && freq_input_open) {
            if(!subghz_scene_signal_settings_save_or_report(subghz, edited_frequency)) return true;
            freq_input_open = false;
            char freq_buf[12];
            subghz_scene_signal_settings_format_freq(
                freq_buf, sizeof(freq_buf), subghz->txrx->preset->frequency);
            VariableItem* frequency_item =
                variable_item_list_get(subghz->variable_item_list, SignalSettingsIndexFrequency);
            variable_item_set_current_value_text(frequency_item, freq_buf);
            wheel_input_reset(subghz->wheel_input);
            view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
            return true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        if(freq_input_open) {
            freq_input_open = false;
            wheel_input_reset(subghz->wheel_input);
            view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
            return true;
        }
        if(byte_input_open) {
            byte_input_open = false;
            view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdVariableItemList);
            return true;
        }
        return !subghz_scene_signal_settings_save_or_report(subghz, 0);
    }
    return false;
}

void subghz_scene_signal_settings_on_exit(void* context) {
    SubGhz* subghz = context;

    furi_assert(subghz);

    wheel_input_reset(subghz->wheel_input);
    subghz_scene_signal_settings_save(subghz, 0);

    // Clear views
    variable_item_list_set_selected_item(subghz->variable_item_list, 0);
    variable_item_list_reset(subghz->variable_item_list);
    byte_input_set_result_callback(subghz->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(subghz->byte_input, "");
    furi_string_free(byte_input_text);
    freq_item = NULL;
    freq_input_open = false;
    byte_input_open = false;
}

SUBGHZ_SCENE_PLUGIN_DEFINE(signal_settings)
