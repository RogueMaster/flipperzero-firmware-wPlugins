#include "subghz_wardriving_i.h"
#include "assets_icons.h"
#include "subghz/types.h"
#include <furi.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <toolbox/stream/file_stream.h>
#include <lib/subghz/blocks/generic.h>
#include <lib/subghz/protocols/bin_raw.h>
#include <toolbox/name_generator.h>
#include "helpers/subghz_wardriving_txrx_i.h"
#include <cfw/cfw.h>

#define TAG "SubGhzWarDriving_i"

// Deleting old signals makes room for a send as well as for a reception: the list is what
// is holding the heap, so the oldest record goes and the send tries again. Only records
// older than the one being sent are dropped. RX is stopped here, so nothing else changes the list
static bool subghz_tx_make_room(SubGhz* subghz) {
    uint16_t idx;
    if(!subghz->last_settings->delete_old_signals ||
       !subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx) || (idx == 0)) {
        return false;
    }

    subghz_wardriving_history_delete_item(subghz->history, 0);
    subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
    return true;
}

bool subghz_tx_start(SubGhz* subghz, FlipperFormat* flipper_format) {
    subghz->state_notifications = SubGhzNotificationStateIDLE;
    // The protocols repeat for as long as this is set, and finish the packet after that. So even a
    // short press sends all that the receiver needs
    subghz_block_generic_global.endless_tx = true;
    SubGhzTxRxStartTxState state = SubGhzTxRxStartTxStateErrorNoAnswer;
    // Asked here, before the encoder moves a rolling counter. Not in txrx: without a module, Emulate
    // still has to get through to the encoder to restore the button of a file
    if(!subghz_wardriving_txrx_radio_device_is_lost(subghz->txrx)) {
        do {
            state = subghz_wardriving_txrx_tx_start(subghz->txrx, flipper_format);
        } while((state == SubGhzTxRxStartTxStateErrorNoMemory) && subghz_tx_make_room(subghz));
    }
    if(state == SubGhzTxRxStartTxStateOk) {
        subghz->state_notifications = SubGhzNotificationStateTx;
        return true;
    }

    subghz_block_generic_global.endless_tx = false;
    notification_message(subghz->notifications, &sequence_error);
    scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneNotSent, state);
    scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNotSent);
    return false;
}

bool subghz_tx_is_running(SubGhz* subghz) {
    furi_assert(subghz);
    if((subghz->state_notifications != SubGhzNotificationStateTx) ||
       subghz_devices_is_async_complete_tx(subghz->txrx->radio_device)) {
        return false;
    }
    notification_message(subghz->notifications, &sequence_blink_magenta_10);
    return true;
}

const char* subghz_tx_error_text(SubGhzTxRxStartTxState state) {
    switch(state) {
    case SubGhzTxRxStartTxStateErrorOnlyRx:
        return "Blocked";
    case SubGhzTxRxStartTxStateErrorNoEncoder:
        return "Not supported";
    case SubGhzTxRxStartTxStateErrorNoAnswer:
        return "No answer";
    case SubGhzTxRxStartTxStateErrorNoMemory:
        return "Memory full";
    default:
        return "Bad signal";
    }
}

void subghz_panel_callback(void* context, uint32_t event) {
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, event);
}

void subghz_format_frequency(uint32_t frequency, char* out, size_t size) {
    snprintf(out, size, "%lu.%02lu", frequency / 1000000, frequency / 10000 % 100);
}

void subghz_panel_set_radio(SubGhzPanelModel* model, const SubGhzRadioPreset* preset) {
    char frequency[12];
    subghz_format_frequency(preset->frequency, frequency, sizeof(frequency));
    snprintf(
        model->info, sizeof(model->info), "%s %.2s", frequency, furi_string_get_cstr(preset->name));
}

void subghz_panel_set_signal(SubGhz* subghz, SubGhzPanelModel* model) {
    FuriString* text = furi_string_alloc();
    subghz_protocol_decoder_base_get_string(
        subghz_wardriving_txrx_get_decoder(subghz->txrx), text);

    const char* line = furi_string_get_cstr(text);
    const size_t length = strcspn(line, "\r\n");
    strlcpy(model->title, line, MIN(length + 1, sizeof(model->title)));
    line += length;
    line += strspn(line, "\r\n");
    strlcpy(model->text, line, sizeof(model->text));
    furi_string_free(text);
}

void subghz_panel_set_gps(SubGhz* subghz, SubGhzPanelModel* model) {
    model->gps = subghz_gps_get_report(subghz);
    model->source.protocol = subghz->last_settings->gps_protocol;
    model->source.baudrate = subghz->last_settings->gps_baudrate;
    model->source.pins = subghz->last_settings->gps_pins;
}

bool subghz_signal_load(SubGhz* subghz, uint16_t* idx) {
    furi_assert(subghz);
    // The protocols keep the button and the maker of the last signal in globals
    subghz_wardriving_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
    if(!subghz_wardriving_history_find(subghz->history, subghz->open_id, idx) ||
       !subghz_wardriving_txrx_load_decoder_by_name_protocol(
           subghz->txrx, subghz_wardriving_history_get_protocol_name(subghz->history, *idx))) {
        return false;
    }
    // Not checked: it was serialized by the same decoder
    subghz_protocol_decoder_base_deserialize(
        subghz_wardriving_txrx_get_decoder(subghz->txrx),
        subghz_wardriving_history_get_raw_data(subghz->history, *idx));
    return true;
}

void subghz_signal_tune(SubGhz* subghz, uint16_t idx) {
    const SubGhzRadioPreset* preset =
        subghz_wardriving_history_get_radio_preset(subghz->history, idx);
    subghz_wardriving_txrx_set_tx_power(
        preset->data, preset->data_size, subghz->last_settings->tx_power);
    subghz_wardriving_txrx_set_preset(
        subghz->txrx,
        furi_string_get_cstr(preset->name),
        preset->frequency,
        preset->data,
        preset->data_size);
}

bool subghz_signal_send(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_wardriving_txrx_stop(subghz->txrx);

    uint16_t idx;
    if(subghz_signal_load(subghz, &idx)) {
        subghz_signal_tune(subghz, idx);
        if(subghz_tx_start(subghz, subghz_wardriving_history_get_raw_data(subghz->history, idx))) {
            // Room for the send may have cost older ones their place
            if(subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx) &&
               (subghz_wardriving_history_get_type_protocol(subghz->history, idx) ==
                SubGhzProtocolTypeDynamic)) {
                // The counter has moved on, and the file has the old one
                subghz_wardriving_history_set_save_state(
                    subghz->history, idx, SubGhzSaveStateNone);
            }
            return true;
        }
    }
    subghz_rx_restart(subghz);
    return false;
}

void subghz_signal_release(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_block_generic_global.endless_tx = false;
}

bool subghz_signal_tick(SubGhz* subghz) {
    if(subghz_tx_is_running(subghz)) return true;
    subghz_signal_stop(subghz);
    return false;
}

void subghz_signal_stop(SubGhz* subghz) {
    furi_assert(subghz);
    if(subghz->state_notifications == SubGhzNotificationStateTx) subghz_rx_restart(subghz);
}

void subghz_rx_restart(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_block_generic_global.endless_tx = false;
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz_wardriving_txrx_set_preset_internal(
        subghz->txrx,
        subghz->last_settings->frequency,
        subghz->last_settings->preset_index,
        subghz->last_settings->tx_power);

    // What they were in the middle of is gone
    subghz_receiver_reset(subghz_wardriving_txrx_get_receiver(subghz->txrx));
    subghz_wardriving_txrx_rx_start(subghz->txrx);
    subghz->state_notifications = SubGhzNotificationStateRx;
}

void subghz_radio_stop(SubGhz* subghz) {
    furi_assert(subghz);
    subghz_signal_release(subghz);
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz->state_notifications = SubGhzNotificationStateIDLE;
}

bool subghz_list_is_full(SubGhz* subghz) {
    furi_assert(subghz);
    return !subghz->last_settings->delete_old_signals &&
           subghz_wardriving_history_was_full(subghz->history);
}

void subghz_radio_tick(SubGhz* subghz) {
    furi_assert(subghz);
    if((subghz->txrx->txrx_state != SubGhzTxRxStateRx) ||
       !subghz_wardriving_txrx_radio_device_is_lost(subghz->txrx)) {
        return;
    }
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz_wardriving_txrx_radio_device_drop_external(subghz->txrx);
    subghz_rx_restart(subghz);
    subghz_view_receiver_show_message(
        subghz->subghz_receiver, "Module lost", "now internal", true);
    notification_message(subghz->notifications, &sequence_error);
}

// Green: signals get a position, red: they do not, cyan: GPS is off, dark: the list has no room
static void subghz_rx_blink(SubGhz* subghz) {
    if(subghz_list_is_full(subghz)) return;
    const SubGhzGpsState state = subghz_gps_get_report(subghz).state;
    notification_message(
        subghz->notifications,
        (state == SubGhzGpsStateReady) ? &sequence_blink_green_10 :
        (state == SubGhzGpsStateOff)   ? &sequence_blink_cyan_10 :
                                         &sequence_blink_red_10);
}

void subghz_rx_tick(SubGhz* subghz) {
    furi_assert(subghz);
    if(subghz->txrx->txrx_state != SubGhzTxRxStateRx) return;

    subghz_wardriving_txrx_hopper_update(subghz->txrx, subghz->last_settings->hopping_threshold);
    if(subghz->state_notifications == SubGhzNotificationStateRx) {
        subghz_rx_blink(subghz);
    } else if(subghz->state_notifications == SubGhzNotificationStateRxDone) {
        // It only sounds where the new signal is seen
        const bool read = scene_manager_get_current_scene(subghz->scene_manager) ==
                          SubGhzSceneReceiver;
        notification_message(
            subghz->notifications,
            !read          ? &sequence_blink_green_100 :
            subghz->locked ? &subghz_sequence_rx_locked :
                             &subghz_sequence_rx);
        subghz->state_notifications = SubGhzNotificationStateRx;
    }
}

SubGhzGpsReport subghz_gps_get_report(SubGhz* subghz) {
    furi_assert(subghz);
    return subghz_gps_report(subghz->gps, subghz->last_settings->gps_protocol);
}

void subghz_gps_reload(SubGhz* subghz) {
    furi_assert(subghz);
    // Taken away first: a signal that comes in while the source restarts must not ask it, and
    // starting one reads the SD card, which is too long to hold the lock
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    SubGhzGPS* gps = subghz->gps;
    subghz->gps = NULL;
    furi_mutex_release(subghz->history_mutex);

    gps = subghz_gps_apply(
        gps,
        subghz->last_settings->gps_protocol,
        subghz->last_settings->gps_baudrate,
        subghz->last_settings->gps_pins);

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz->gps = gps;
    furi_mutex_release(subghz->history_mutex);
}

bool subghz_bin_raw_is_on(SubGhz* subghz) {
    furi_assert(subghz);
    return (subghz->last_settings->repeater_state != SubGhzRepeaterStateOff) ||
           (subghz->last_settings->filter & SubGhzProtocolFlag_BinRAW);
}

void subghz_settings_save(SubGhz* subghz) {
    furi_assert(subghz);
    if(!subghz_wardriving_last_settings_save(subghz->last_settings)) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nsettings");
    }
}

static bool subghz_key_load(SubGhz* subghz, const char* file_path) {
    furi_assert(subghz);
    furi_assert(file_path);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* fff_data_file = flipper_format_file_alloc(storage);
    FlipperFormat* fff_data = subghz_wardriving_txrx_get_fff_data(subghz->txrx);

    const char* error = "Cannot parse\nfile";
    FuriString* temp_str = furi_string_alloc();
    uint32_t temp_data32;

    do {
        stream_clean(flipper_format_get_raw_stream(fff_data));
        if(!flipper_format_file_open_existing(fff_data_file, file_path)) {
            FURI_LOG_E(TAG, "Error open file %s", file_path);
            error = "Cannot open\nfile";
            break;
        }

        if(!flipper_format_read_header(fff_data_file, temp_str, &temp_data32)) {
            FURI_LOG_E(TAG, "Missing or incorrect header");
            break;
        }

        if((furi_string_cmp(temp_str, SUBGHZ_KEY_FILE_TYPE) &&
            furi_string_cmp(temp_str, SUBGHZ_RAW_FILE_TYPE)) ||
           (temp_data32 != SUBGHZ_KEY_FILE_VERSION)) {
            FURI_LOG_E(TAG, "Type or version mismatch");
            break;
        }

        //Load frequency
        if(!flipper_format_read_uint32(fff_data_file, "Frequency", &temp_data32, 1)) {
            FURI_LOG_E(TAG, "Missing Frequency");
            break;
        }

        if(!subghz_wardriving_txrx_radio_device_is_frequency_valid(subghz->txrx, temp_data32)) {
            error = "Frequency not\nsupported by\nthe radio";
            break;
        }

        //Load preset
        if(!flipper_format_read_string(fff_data_file, "Preset", temp_str)) {
            FURI_LOG_E(TAG, "Missing Preset");
            break;
        }

        furi_string_set_str(
            temp_str, subghz_wardriving_txrx_get_preset_name(furi_string_get_cstr(temp_str)));
        if(furi_string_empty(temp_str)) break;
        SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(subghz->txrx);

        if(!furi_string_cmp(temp_str, "CUSTOM")) {
            //TODO FL-3551: add Custom_preset_module
            //delete preset if it already exists
            subghz_setting_delete_custom_preset(setting, furi_string_get_cstr(temp_str));
            //load custom preset from file
            if(!subghz_setting_load_custom_preset(
                   setting, furi_string_get_cstr(temp_str), fff_data_file)) {
                FURI_LOG_E(TAG, "Missing Custom preset");
                break;
            }
        }

        //Load latitude and longitude if present
        SubGhzGeoPoint point = SUBGHZ_GEO_NONE;
        //Strict mode to fail if next key doesn't match, instead of reading whole file
        flipper_format_set_strict_mode(fff_data_file, true);
        //Save position and seek instead of rewinding whole file when keys aren't found
        Stream* fff_raw_stream = flipper_format_get_raw_stream(fff_data_file);
        size_t pos_before_lat_lon = stream_tell(fff_raw_stream);
        if(!flipper_format_read_float(fff_data_file, "Lat", &point.latitude, 1) ||
           !flipper_format_read_float(fff_data_file, "Lon", &point.longitude, 1)) {
            stream_seek(fff_raw_stream, pos_before_lat_lon, StreamOffsetFromStart);
            //Fallback to older keys "Latitute", "Longitude"
            if(!flipper_format_read_float(fff_data_file, "Latitute", &point.latitude, 1) ||
               !flipper_format_read_float(fff_data_file, "Longitude", &point.longitude, 1)) {
                stream_seek(fff_raw_stream, pos_before_lat_lon, StreamOffsetFromStart);
            }
        }
        flipper_format_set_strict_mode(fff_data_file, false);
        subghz->file_point = point;

        size_t preset_index =
            subghz_setting_get_inx_preset_by_name(setting, furi_string_get_cstr(temp_str));

        subghz_wardriving_txrx_set_preset_internal(
            subghz->txrx, temp_data32, preset_index, subghz->last_settings->tx_power);

        //Load protocol
        if(!flipper_format_read_string(fff_data_file, "Protocol", temp_str)) {
            FURI_LOG_E(TAG, "Missing Protocol");
            break;
        }
        if(!furi_string_cmp(temp_str, "RAW")) {
            error = "RAW files open\nin the Sub-GHz\napp";
            break;
        }

        stream_copy_full(
            flipper_format_get_raw_stream(fff_data_file), flipper_format_get_raw_stream(fff_data));

        if(!subghz_wardriving_txrx_load_decoder_by_name_protocol(
               subghz->txrx, furi_string_get_cstr(temp_str))) {
            FURI_LOG_E(TAG, "Protocol not found");
            break;
        }
        if(subghz_protocol_decoder_base_deserialize(
               subghz_wardriving_txrx_get_decoder(subghz->txrx), fff_data) !=
           SubGhzProtocolStatusOk) {
            error = "Error in protocol\nparameters\ndescription";
            break;
        }
        error = NULL;
    } while(0);

    furi_string_free(temp_str);
    flipper_format_free(fff_data_file);
    furi_record_close(RECORD_STORAGE);

    if(error) dialog_message_show_storage_error(subghz->dialogs, error);
    return !error;
}

// Everything up to the protocol, the position if there is one, and the rest. The loader of this
// app expects it in that place, other apps skip the lines they do not know
static bool subghz_write_signal(
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    Storage* storage,
    const char* path) {
    Stream* signal = flipper_format_get_raw_stream(flipper_format);
    FuriString* position = furi_string_alloc();
    size_t head = 0;

    if(subghz_geo_is_known(point) && flipper_format_rewind(flipper_format) &&
       flipper_format_read_string(flipper_format, "Protocol", position) &&
       stream_seek_to_char(signal, '\n', StreamDirectionBackward)) {
        head = stream_tell(signal) + 1;
        furi_string_printf(
            position, "Lat: %f\nLon: %f\n", (double)point.latitude, (double)point.longitude);
    } else {
        furi_string_reset(position);
    }
    const size_t tail = stream_size(signal) - head;

    Stream* file = file_stream_alloc(storage);
    bool written = file_stream_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                   stream_rewind(signal) && (stream_copy(signal, file, head) == head) &&
                   (stream_write_string(file, position) == furi_string_size(position)) &&
                   (stream_copy(signal, file, tail) == tail);
    // Closing writes what is left, so a full card can show only here
    written = file_stream_close(file) && written;
    stream_free(file);
    furi_string_free(position);
    return written;
}

void subghz_make_folders(Storage* storage) {
    storage_simply_mkdir(storage, EXT_PATH("subghz"));
    storage_simply_mkdir(storage, SUBGHZ_WARDR_APP_FOLDER);
    storage_simply_mkdir(storage, SUBGHZ_WARDR_APP_FOLDER "/autosaved");
}

bool subghz_save_protocol_to_file(
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    const char* dev_file_name,
    bool replaces) {
    furi_assert(flipper_format);
    furi_assert(dev_file_name);

    Storage* storage = furi_record_open(RECORD_STORAGE);

    //removing additional fields
    flipper_format_delete_key(flipper_format, "Repeat");
    //flipper_format_delete_key(flipper_format, "Manufacture");

    // Not over a file that is there: that one stays as it is until all of the new one is written
    FuriString* part = furi_string_alloc_set_str(dev_file_name);
    if(replaces) furi_string_cat_str(part, ".part");
    const char* part_path = furi_string_get_cstr(part);
    bool saved = subghz_write_signal(flipper_format, point, storage, part_path);
    if(!saved && !storage_file_exists(storage, part_path)) {
        // Another card since the app was started? A full one has the file, and trying again on it
        // takes seconds
        subghz_make_folders(storage);
        saved = subghz_write_signal(flipper_format, point, storage, part_path);
    }
    if(!saved) {
        // Half a signal would look saved
        storage_simply_remove(storage, part_path);
    } else if(replaces) {
        saved = storage_common_rename(storage, part_path, dev_file_name) == FSE_OK;
    }

    furi_string_free(part);
    furi_record_close(RECORD_STORAGE);
    return saved;
}

void subghz_file_name_make(SubGhz* subghz, uint16_t idx, bool detailed, char* name) {
    furi_assert(subghz);
    const char* prefix = subghz->last_settings->protocol_file_names ?
                             subghz_wardriving_history_get_protocol_name(subghz->history, idx) :
                             SUBGHZ_APP_FILENAME_PREFIX;
    DateTime time = subghz_wardriving_history_get_datetime(subghz->history, idx);
    if(detailed) {
        name_generator_make_detailed_datetime(
            name, SUBGHZ_MAX_LEN_NAME, prefix, &time, cfw_settings.file_naming_prefix_after);
    } else {
        name_generator_make_auto_datetime(name, SUBGHZ_MAX_LEN_NAME, prefix, &time);
    }
    // "Telcoma/Cardin EDGE" would be a file in another folder
    for(char* c = name; (c = strchr(c, '/')) != NULL; c++) {
        *c = '_';
    }
}

void subghz_file_name_get(SubGhz* subghz, char* name, size_t size) {
    furi_assert(subghz);
    FuriString* text = furi_string_alloc();
    path_extract_filename(subghz->file_path, text, true);
    strlcpy(name, furi_string_get_cstr(text), size);
    furi_string_free(text);
}

bool subghz_save_history_item(SubGhz* subghz, uint16_t idx, const char* folder) {
    furi_assert(subghz);
    char file[SUBGHZ_MAX_LEN_NAME] = {0};
    subghz_file_name_make(subghz, idx, true, file);

    // One that is not taken
    const char* extension = SUBGHZ_APP_FILENAME_EXTENSION;
    FuriString* path = furi_string_alloc();
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_get_next_filename(storage, folder, file, extension, path, sizeof(file));
    furi_record_close(RECORD_STORAGE);
    strlcpy(file, furi_string_get_cstr(path), sizeof(file));
    furi_string_printf(path, "%s/%s%s", folder, file, extension);

    const bool saved = subghz_save_protocol_to_file(
        subghz_wardriving_history_get_raw_data(subghz->history, idx),
        subghz_wardriving_history_get_point(subghz->history, idx),
        furi_string_get_cstr(path),
        false);
    furi_string_free(path);
    subghz_wardriving_history_set_save_state(
        subghz->history, idx, saved ? SubGhzSaveStateSaved : SubGhzSaveStateNone);
    return saved;
}

// Each signal is tried once, so a failing card cannot spin here
void subghz_autosave(SubGhz* subghz) {
    furi_assert(subghz);
    bool failed = false;
    bool found = true;
    while(found) {
        found = false;
        // Taken for one signal at a time, so that a new one gets in between
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        const uint16_t count = subghz_wardriving_history_get_count(subghz->history);
        for(uint16_t i = 0; (i < count) && !found; i++) {
            if(subghz_wardriving_history_get_save_state(subghz->history, i) !=
               SubGhzSaveStateQueued) {
                continue;
            }
            found = true;
            if(!subghz_save_history_item(subghz, i, SUBGHZ_WARDR_APP_FOLDER "/autosaved")) {
                failed = true;
            }
        }
        furi_mutex_release(subghz->history_mutex);
    }
    if(failed) {
        subghz_view_receiver_show_message(
            subghz->subghz_receiver, "Not autosaved", "SD card?", true);
        notification_message(subghz->notifications, &sequence_error);
    }
}

bool subghz_load_protocol_from_file(SubGhz* subghz) {
    furi_assert(subghz);

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(
        &browser_options, SUBGHZ_APP_FILENAME_EXTENSION, &I_sub1_10px);
    browser_options.base_path = SUBGHZ_WARDR_APP_FOLDER;

    // The browser walks the whole folder and spins up its own worker thread, so
    // give it the RX pipeline's heap for the duration. subghz_key_load() below
    // brings the pipeline back up on its own.
    subghz_wardriving_txrx_rx_pipeline_release(subghz->txrx);

    // Input events and views are managed by file_select
    bool res = dialog_file_browser_show(
        subghz->dialogs, subghz->file_path, subghz->file_path, &browser_options);

    if(res) {
        res = subghz_key_load(subghz, furi_string_get_cstr(subghz->file_path));
    }

    return res;
}

bool subghz_rename_file(SubGhz* subghz, const char* path) {
    furi_assert(subghz);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool renamed =
        storage_common_rename(storage, furi_string_get_cstr(subghz->file_path), path) == FSE_OK;
    furi_record_close(RECORD_STORAGE);
    if(!renamed) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot rename\n file/directory");
    }
    return renamed;
}

bool subghz_delete_file(SubGhz* subghz) {
    furi_assert(subghz);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool result = storage_simply_remove(storage, furi_string_get_cstr(subghz->file_path));
    furi_record_close(RECORD_STORAGE);

    subghz_file_name_clear(subghz);

    return result;
}

void subghz_file_name_clear(SubGhz* subghz) {
    furi_assert(subghz);
    furi_string_set(subghz->file_path, SUBGHZ_WARDR_APP_FOLDER);
}
