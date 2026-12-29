#include "subghz_wardriving_txrx_i.h" // IWYU pragma: keep

#include <lib/subghz/protocols/protocol_items.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/blocks/custom_btn.h>
#include <lib/subghz/blocks/generic.h>
#include <lib/subghz/protocols/public_api.h>
#include <lib/subghz/protocols/bin_raw.h>
#include <lib/subghz/protocols/keeloq.h>
#include <lib/subghz/protocols/hormann.h>
#include <lib/subghz/protocols/came_twee.h>
#include <lib/subghz/protocols/nice_flor_s.h>

#include <power/power_service/power.h>
#include <storage/storage.h>

// Free block a send needs once the encoder is allocated: the driver's buffer, the same size for
// the external module, and a name the encoder may keep. All else it reads is freed by then
#define SUBGHZ_TX_RADIO_BLOCK (FURI_HAL_SUBGHZ_ASYNC_TX_BUFFER_FULL * sizeof(uint32_t) + 64)

// An upload buffer has to come out of one block, and the five below are the only ones that
// need more than the default. RAW only gets the default: it takes its buffers later, when it
// reads the signal
static const struct {
    const char* name;
    uint16_t block;
} subghz_wardriving_txrx_tx_block_table[] = {
    {SUBGHZ_PROTOCOL_NICE_FLOR_S_NAME, 15360}, // 3648 timings, an O-Code cert press
    {SUBGHZ_PROTOCOL_BIN_RAW_NAME, 11008}, // 2560 timings and 512 bytes of data
    {SUBGHZ_PROTOCOL_KEELOQ_NAME, 8192}, // 1872 timings, a counter mode resync pack
    {SUBGHZ_PROTOCOL_HORMANN_HSM_NAME, 8192}, // 1850 timings
    {SUBGHZ_PROTOCOL_CAME_TWEE_NAME, 6656}, // 1536 timings
};

size_t subghz_wardriving_txrx_tx_block_need(const char* protocol) {
    if(protocol != NULL) {
        for(size_t i = 0; i < COUNT_OF(subghz_wardriving_txrx_tx_block_table); i++) {
            if(strcmp(protocol, subghz_wardriving_txrx_tx_block_table[i].name) == 0) {
                return subghz_wardriving_txrx_tx_block_table[i].block;
            }
        }
    }
    return SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT;
}

// An encoder wants its upload buffer in one piece, and a heap the history has cut into
// small pieces has none to give. So one block is held, sized to the widest protocol the
// history actually holds - a KeeLoq only session does not pay for Nice FloR-S - and handed
// back at send time, the only moment it is needed
static void* subghz_wardriving_txrx_tx_block = NULL;
static size_t subghz_wardriving_txrx_tx_block_held = 0;
static size_t subghz_wardriving_txrx_tx_block_wanted = 0;

void subghz_wardriving_txrx_tx_block_drop(void) {
    free(subghz_wardriving_txrx_tx_block);
    subghz_wardriving_txrx_tx_block = NULL;
    subghz_wardriving_txrx_tx_block_held = 0;
}

// The largest free block is reported with the allocator header counted in, and a request
// spends that header too, so the slack has to be what the header actually costs and
// no more: asking for more than that fails to take back the very block just freed
bool subghz_wardriving_txrx_tx_memory_available(size_t need) {
    return memmgr_heap_get_max_free_block() >= need + 8;
}

static bool subghz_wardriving_txrx_tx_block_take(size_t need) {
    if((need == 0) || (subghz_wardriving_txrx_tx_block != NULL)) return true;
    if(!subghz_wardriving_txrx_tx_memory_available(need)) return false;
    subghz_wardriving_txrx_tx_block = malloc(need);
    subghz_wardriving_txrx_tx_block_held = need;
    return true;
}

void subghz_wardriving_txrx_tx_block_take_back(void) {
    subghz_wardriving_txrx_tx_block_take(subghz_wardriving_txrx_tx_block_wanted);
}

size_t subghz_wardriving_txrx_tx_block_size(void) {
    return subghz_wardriving_txrx_tx_block_held;
}

void subghz_wardriving_txrx_tx_block_shrink(size_t need) {
    subghz_wardriving_txrx_tx_block_wanted = MIN(subghz_wardriving_txrx_tx_block_wanted, need);
    if(need < subghz_wardriving_txrx_tx_block_held) subghz_wardriving_txrx_tx_block_reserve(need);
}

bool subghz_wardriving_txrx_tx_block_reserve(size_t need) {
    if(subghz_wardriving_txrx_tx_block_held == need) {
        subghz_wardriving_txrx_tx_block_wanted = need;
        return true;
    }
    const size_t previous = subghz_wardriving_txrx_tx_block_held;
    subghz_wardriving_txrx_tx_block_drop();
    if(subghz_wardriving_txrx_tx_block_take(need)) {
        subghz_wardriving_txrx_tx_block_wanted = need;
        return true;
    }
    // Growing failed, so put back what was there rather than leave the history unguarded
    subghz_wardriving_txrx_tx_block_take(previous);
    return false;
}

#define TAG "SubGhzWarDrivingTxRx"

static void subghz_wardriving_txrx_module_power(bool on) {
    Power* power = furi_record_open(RECORD_POWER);
    power_enable_otg(power, on);
    furi_record_close(RECORD_POWER);
}

static void subghz_wardriving_txrx_receiver_alloc(SubGhzWarDrivingTxRx* instance) {
    instance->receiver = subghz_receiver_alloc_init(instance->environment);
    subghz_receiver_set_filter(instance->receiver, instance->filter);
    subghz_receiver_set_rx_callback(
        instance->receiver, instance->rx_callback, instance->rx_callback_context);
    subghz_wardriving_worker_set_context(instance->worker, instance->receiver);
}

static void subghz_wardriving_txrx_receiver_free(SubGhzWarDrivingTxRx* instance) {
    subghz_receiver_free(instance->receiver);
    instance->receiver = NULL;
    // Pointed into a decoder slot that is now gone.
    instance->decoder_result = NULL;
    instance->bin_raw_fed = false;
}

/**
 * The RX pipeline is the app's heap hog: the worker holds an 8K sample stream
 * plus its own thread stack (~10K), the receiver instantiates every protocol
 * decoder in the registry (~17K) and the environment carries the keeloq
 * keystore (~4K). None of it is needed while the user sits in a menu or in the
 * file browser, so it is allocated on demand and released again by
 * subghz_wardriving_txrx_rx_pipeline_release().
 */
static void subghz_wardriving_txrx_rx_pipeline_alloc(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(instance->receiver) return;

    instance->environment = subghz_environment_alloc();
    subghz_environment_load_keystore(instance->environment, SUBGHZ_KEYSTORE_DIR_NAME);
    subghz_environment_load_keystore(instance->environment, SUBGHZ_KEYSTORE_DIR_USER_NAME);
    subghz_environment_set_alutech_at_4n_rainbow_table_file_name(
        instance->environment, SUBGHZ_ALUTECH_AT_4N_DIR_NAME);
    subghz_environment_set_nice_flor_s_rainbow_table_file_name(
        instance->environment, SUBGHZ_NICE_FLOR_S_DIR_NAME);
    subghz_environment_set_protocol_registry(
        instance->environment, (void*)&subghz_protocol_registry);

    instance->worker = subghz_wardriving_worker_alloc();
    subghz_wardriving_worker_set_overrun_callback(
        instance->worker, (SubGhzWarDrivingWorkerOverrunCallback)subghz_receiver_reset);
    subghz_wardriving_worker_set_pair_callback(
        instance->worker, (SubGhzWarDrivingWorkerPairCallback)subghz_receiver_decode);

    subghz_wardriving_txrx_receiver_alloc(instance);
}

void subghz_wardriving_txrx_rx_pipeline_release(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(!instance->receiver) return;
    // The radio still streams into the worker while TX/RX is running.
    if(instance->txrx_state == SubGhzTxRxStateRx || instance->txrx_state == SubGhzTxRxStateTx)
        return;

    subghz_wardriving_worker_free(instance->worker);
    instance->worker = NULL;
    subghz_wardriving_txrx_receiver_free(instance);
    subghz_environment_free(instance->environment);
    instance->environment = NULL;
}

void subghz_wardriving_txrx_receiver_renew(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    furi_assert(instance->receiver);
    subghz_wardriving_txrx_stop(instance);
    subghz_wardriving_txrx_receiver_free(instance);
    subghz_wardriving_txrx_receiver_alloc(instance);
}

SubGhzWarDrivingTxRx* subghz_wardriving_txrx_alloc(void) {
    SubGhzWarDrivingTxRx* instance = malloc(sizeof(SubGhzWarDrivingTxRx));
    subghz_wardriving_txrx_tx_block_reserve(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
    instance->setting = subghz_setting_alloc();
    subghz_setting_load(instance->setting, EXT_PATH("subghz/assets/setting_user"));

    instance->preset = malloc(sizeof(SubGhzRadioPreset));
    instance->preset->name = furi_string_alloc();

    instance->txrx_state = SubGhzTxRxStateSleep;

    subghz_wardriving_txrx_hopper_set_state(instance, SubGhzHopperStateOFF);
    subghz_wardriving_txrx_speaker_set_state(instance, SubGhzSpeakerStateDisable);

    instance->fff_data = flipper_format_string_alloc();

    instance->worker = NULL;
    instance->environment = NULL;
    instance->receiver = NULL;
    instance->transmitter = NULL;
    instance->decoder_result = NULL;
    instance->filter = SubGhzProtocolFlag_Decodable;
    instance->rx_callback = NULL;
    instance->rx_callback_context = NULL;

    // The keystore itself is only read when the pipeline comes up; here we just
    // answer "is there a database at all" without paying for it.
    Storage* storage = furi_record_open(RECORD_STORAGE);
    instance->is_database_loaded = storage_common_stat(storage, SUBGHZ_KEYSTORE_DIR_NAME, NULL) ==
                                   FSE_OK;
    furi_record_close(RECORD_STORAGE);

    //set default device External
    subghz_devices_init();
    instance->radio_device_type = SubGhzRadioDeviceTypeInternal;
    instance->radio_device_type =
        subghz_wardriving_txrx_radio_device_set(instance, SubGhzRadioDeviceTypeExternalCC1101);

    return instance;
}

void subghz_wardriving_txrx_free(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);

    subghz_wardriving_txrx_tx_block_wanted = 0;
    subghz_wardriving_txrx_tx_block_drop();

    subghz_wardriving_txrx_radio_device_set(instance, SubGhzRadioDeviceTypeInternal);
    subghz_devices_deinit();

    if(instance->worker) subghz_wardriving_worker_free(instance->worker);
    if(instance->receiver) subghz_receiver_free(instance->receiver);
    if(instance->environment) subghz_environment_free(instance->environment);
    flipper_format_free(instance->fff_data);
    furi_string_free(instance->preset->name);
    subghz_setting_free(instance->setting);

    free(instance->preset);
    free(instance);
}

bool subghz_wardriving_txrx_is_database_loaded(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return instance->is_database_loaded;
}

void subghz_wardriving_txrx_set_preset(
    SubGhzWarDrivingTxRx* instance,
    const char* preset_name,
    uint32_t frequency,
    uint8_t* preset_data,
    size_t preset_data_size) {
    furi_assert(instance);
    furi_string_set(instance->preset->name, preset_name);

    SubGhzRadioPreset* preset = instance->preset;
    preset->frequency = frequency;
    preset->data = preset_data;
    preset->data_size = preset_data_size;
}

uint8_t* subghz_wardriving_txrx_set_tx_power(
    uint8_t* preset_data,
    size_t preset_data_size,
    uint8_t tx_power) {
#define PRESET_POWER_OFFSET_FM 8
#define PRESET_POWER_OFFSET_AM 7
#define TX_PATABLE_OFFSET_AM   8
#define TX_PATABLE_COUNT       17

    //I had to skip the +10dBM and -6dBm Values, use only ones AM/FM have in common.
    //Highest Value is 12dBm for AM, 10 for FM. So Menu needs to reflect that.
    static const uint8_t tx_pa_table[TX_PATABLE_COUNT] = {
        0,
        0xC0, //12dBm
        0xCD, //7dBm
        0x86, //5dBm
        0x50, //0dBm
        0x26, // -10dBm
        0x1D, // -15dBm
        0x17, //-20dBm
        0x03, //-30dBm
        0xC0, // 10dBm
        0xC8, //7dBm
        0x84, //5dBm
        0x60, //0dBm
        0x34, //-10dBm
        0x1D, //-15dBm
        0x0E, // -20dBm
        0x12, //-30dBm
    };

    //Grab the AM and FM byte now, so we can do proper checks.
    uint8_t fm_byte = preset_data[preset_data_size - PRESET_POWER_OFFSET_FM];
    uint8_t am_byte = preset_data[preset_data_size - PRESET_POWER_OFFSET_AM];

    //Set the TX Power Here in the CC1101 register...

    //If we have both bytes 1st bytes set or none, this isnt a preset we can deal with here.
    if(fm_byte && !am_byte) {
        //Use FM Table
        if(tx_power) {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_FM] =
                tx_pa_table[TX_PATABLE_OFFSET_AM + tx_power];
        } else {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_FM] =
                tx_pa_table[1]; //Max Power 0xC0 10dBm
        }
    } else if(am_byte && !fm_byte) {
        //Use AM Table
        if(tx_power) {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_AM] = tx_pa_table[tx_power];
        } else {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_AM] =
                tx_pa_table[1]; //Max Power 0xC0 12dBm
        }
    }

    //Pass back the preset_so we can call one liners.
    return preset_data;
}

const char* subghz_wardriving_txrx_get_preset_name(const char* preset) {
    // The firmware only has it the other way around
    static const char names[][7] = {"AM270", "AM650", "FM238", "FM12K", "FM476", "CUSTOM"};
    FuriString* full = furi_string_alloc();
    const char* name = "";
    for(size_t i = 0; (i < COUNT_OF(names)) && !*name; i++) {
        subghz_block_generic_get_preset_name(names[i], full);
        if(!furi_string_cmp_str(full, preset)) name = names[i];
    }
    furi_string_free(full);
    return name;
}

SubGhzRadioPreset subghz_wardriving_txrx_get_preset(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return *instance->preset;
}

static void subghz_wardriving_txrx_begin(SubGhzWarDrivingTxRx* instance, uint8_t* preset_data) {
    furi_assert(instance);
    subghz_devices_reset(instance->radio_device);
    subghz_devices_idle(instance->radio_device);
    subghz_devices_load_preset(instance->radio_device, FuriHalSubGhzPresetCustom, preset_data);
    instance->txrx_state = SubGhzTxRxStateIDLE;
}

static void subghz_wardriving_txrx_speaker_on(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(instance->speaker_state != SubGhzSpeakerStateEnable) return;
    if(furi_hal_speaker_acquire(30)) {
        subghz_devices_set_async_mirror_pin(instance->radio_device, &gpio_speaker);
    } else {
        instance->speaker_state = SubGhzSpeakerStateDisable;
    }
}

static uint32_t subghz_wardriving_txrx_rx(SubGhzWarDrivingTxRx* instance, uint32_t frequency) {
    furi_assert(instance);
    furi_assert(
        instance->txrx_state != SubGhzTxRxStateRx && instance->txrx_state != SubGhzTxRxStateSleep);

    subghz_devices_idle(instance->radio_device);

    uint32_t value = subghz_devices_set_frequency(instance->radio_device, frequency);
    subghz_devices_flush_rx(instance->radio_device);
    subghz_wardriving_txrx_speaker_on(instance);

    subghz_devices_start_async_rx(
        instance->radio_device, subghz_wardriving_worker_rx_callback, instance->worker);
    subghz_wardriving_worker_start(instance->worker);
    instance->txrx_state = SubGhzTxRxStateRx;
    return value;
}

static void subghz_wardriving_txrx_idle(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(instance->txrx_state != SubGhzTxRxStateSleep) {
        subghz_devices_idle(instance->radio_device);
        subghz_wardriving_txrx_speaker_off(instance);
        instance->txrx_state = SubGhzTxRxStateIDLE;
    }
}

static void subghz_wardriving_txrx_rx_end(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    furi_assert(instance->txrx_state == SubGhzTxRxStateRx);

    if(instance->worker && subghz_wardriving_worker_is_running(instance->worker)) {
        subghz_wardriving_worker_stop(instance->worker);
        subghz_devices_stop_async_rx(instance->radio_device);
    }
    subghz_devices_idle(instance->radio_device);
    subghz_wardriving_txrx_speaker_off(instance);
    instance->txrx_state = SubGhzTxRxStateIDLE;
}

void subghz_wardriving_txrx_sleep(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    subghz_devices_sleep(instance->radio_device);
    instance->txrx_state = SubGhzTxRxStateSleep;
}

static bool subghz_wardriving_txrx_tx(SubGhzWarDrivingTxRx* instance, uint32_t frequency) {
    furi_assert(instance);
    furi_assert(instance->txrx_state != SubGhzTxRxStateSleep);

    subghz_devices_idle(instance->radio_device);
    subghz_devices_set_frequency(instance->radio_device, frequency);

    bool ret = subghz_devices_set_tx(instance->radio_device);
    if(ret) {
        subghz_wardriving_txrx_speaker_on(instance);
        instance->txrx_state = SubGhzTxRxStateTx;
    }

    return ret;
}

SubGhzTxRxStartTxState
    subghz_wardriving_txrx_tx_start(SubGhzWarDrivingTxRx* instance, FlipperFormat* flipper_format) {
    furi_assert(instance);
    furi_assert(flipper_format);

    subghz_wardriving_txrx_rx_pipeline_alloc(instance);
    subghz_wardriving_txrx_stop(instance);

    SubGhzTxRxStartTxState ret = SubGhzTxRxStartTxStateErrorParserOthers;
    FuriString* temp_str = furi_string_alloc();
    do {
        if(!flipper_format_rewind(flipper_format)) {
            break;
        }
        if(!flipper_format_read_string(flipper_format, "Protocol", temp_str)) {
            FURI_LOG_E(TAG, "Missing Protocol");
            break;
        }
        SubGhzRadioPreset* preset = instance->preset;
        // Asked first: nobody may delete signals or move a rolling counter for a send that is
        // refused anyway. The driver of the external module does not block any frequency
        if((instance->radio_device_type == SubGhzRadioDeviceTypeInternal) &&
           !furi_hal_subghz_is_tx_allowed(preset->frequency)) {
            FURI_LOG_E(TAG, "Only Rx");
            ret = SubGhzTxRxStartTxStateErrorOnlyRx;
            break;
        }
        // Hand the held block back so the encoder can take it, and measure after that: together
        // with free heap next to it, it can serve a wider protocol than it was held for
        subghz_wardriving_txrx_tx_block_drop();

        bool fits = subghz_wardriving_txrx_tx_memory_available(
            subghz_wardriving_txrx_tx_block_need(furi_string_get_cstr(temp_str)));
        if(fits) {
            instance->transmitter = subghz_transmitter_alloc_init(
                instance->environment, furi_string_get_cstr(temp_str));
            // The radio is asked for before the encoder reads the signal, as that can move a
            // rolling counter. KeeLoq and Alutech packs grow their buffer only after this
            fits = subghz_wardriving_txrx_tx_memory_available(SUBGHZ_TX_RADIO_BLOCK);
        }

        if(!fits) {
            FURI_LOG_E(TAG, "Not enough free heap");
            ret = SubGhzTxRxStartTxStateErrorNoMemory;
        } else if(!instance->transmitter) {
            ret = SubGhzTxRxStartTxStateErrorNoEncoder;
        } else if(
            subghz_transmitter_deserialize(instance->transmitter, flipper_format) ==
            SubGhzProtocolStatusOk) {
            subghz_wardriving_txrx_begin(
                instance,
                subghz_setting_get_preset_data_by_name(
                    instance->setting, furi_string_get_cstr(preset->name)));
            if(subghz_wardriving_txrx_tx(instance, preset->frequency)) {
                subghz_devices_start_async_tx(
                    instance->radio_device, subghz_transmitter_yield, instance->transmitter);
                ret = SubGhzTxRxStartTxStateOk;
            } else {
                // The frequency was checked above
                FURI_LOG_E(TAG, "TX does not start");
                ret = SubGhzTxRxStartTxStateErrorNoAnswer;
            }
        }
        if(ret != SubGhzTxRxStartTxStateOk) {
            if(instance->transmitter) {
                subghz_transmitter_free(instance->transmitter);
                instance->transmitter = NULL;
            }
            subghz_wardriving_txrx_tx_block_take_back();
        }

    } while(false);
    furi_string_free(temp_str);
    return ret;
}

void subghz_wardriving_txrx_rx_start(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    subghz_wardriving_txrx_rx_pipeline_alloc(instance);
    subghz_wardriving_txrx_stop(instance);
    // A send that ended on a tight heap can leave the block untaken. Everything it used is
    // back by now, so this is the moment to try again rather than go without it all session
    subghz_wardriving_txrx_tx_block_take_back();
    subghz_wardriving_txrx_begin(
        instance,
        subghz_setting_get_preset_data_by_name(
            subghz_wardriving_txrx_get_setting(instance),
            furi_string_get_cstr(instance->preset->name)));
    subghz_wardriving_txrx_rx(instance, instance->preset->frequency);
}

static void subghz_wardriving_txrx_tx_stop(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    furi_assert(instance->txrx_state == SubGhzTxRxStateTx);
    //Stop TX
    subghz_devices_stop_async_tx(instance->radio_device);
    subghz_transmitter_stop(instance->transmitter);
    subghz_transmitter_free(instance->transmitter);
    instance->transmitter = NULL;
    subghz_wardriving_txrx_tx_block_take_back();

    subghz_wardriving_txrx_idle(instance);
    subghz_wardriving_txrx_speaker_off(instance);
}

FlipperFormat* subghz_wardriving_txrx_get_fff_data(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return instance->fff_data;
}

SubGhzSetting* subghz_wardriving_txrx_get_setting(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return instance->setting;
}

void subghz_wardriving_txrx_stop(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);

    if(instance->txrx_state == SubGhzTxRxStateTx) {
        subghz_wardriving_txrx_tx_stop(instance);
    } else if(instance->txrx_state == SubGhzTxRxStateRx) {
        subghz_wardriving_txrx_rx_end(instance);
    }
}

void subghz_wardriving_txrx_hopper_update(SubGhzWarDrivingTxRx* instance, float stay_threshold) {
    furi_assert(instance);

    if((instance->txrx_state != SubGhzTxRxStateRx) ||
       (instance->hopper_state == SubGhzHopperStateOFF)) {
        return;
    }
    if(instance->hopper_state == SubGhzHopperStateRSSITimeOut) {
        if(instance->hopper_timeout != 0) {
            instance->hopper_timeout--;
            return;
        }
        instance->hopper_state = SubGhzHopperStateRunning;
    } else if(subghz_devices_get_rssi(instance->radio_device) > stay_threshold) {
        // See RSSI Calculation timings in CC1101 17.3 RSSI
        instance->hopper_timeout = 10;
        instance->hopper_state = SubGhzHopperStateRSSITimeOut;
        return;
    }
    // Select next frequency
    if(instance->hopper_idx_frequency <
       subghz_setting_get_hopper_frequency_count(instance->setting) - 1) {
        instance->hopper_idx_frequency++;
    } else {
        instance->hopper_idx_frequency = 0;
    }

    subghz_wardriving_txrx_rx_end(instance);
    if(instance->receiver) subghz_receiver_reset(instance->receiver);
    instance->preset->frequency =
        subghz_setting_get_hopper_frequency(instance->setting, instance->hopper_idx_frequency);
    subghz_wardriving_txrx_rx(instance, instance->preset->frequency);
}

SubGhzHopperState subghz_wardriving_txrx_hopper_get_state(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return instance->hopper_state;
}

void subghz_wardriving_txrx_hopper_set_state(
    SubGhzWarDrivingTxRx* instance,
    SubGhzHopperState state) {
    furi_assert(instance);
    instance->hopper_state = state;
}

void subghz_wardriving_txrx_speaker_off(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if((instance->speaker_state == SubGhzSpeakerStateDisable) || !furi_hal_speaker_is_mine()) {
        return;
    }
    subghz_devices_set_async_mirror_pin(instance->radio_device, NULL);
    furi_hal_speaker_release();
    if(instance->speaker_state == SubGhzSpeakerStateShutdown)
        instance->speaker_state = SubGhzSpeakerStateDisable;
}

void subghz_wardriving_txrx_speaker_set_state(
    SubGhzWarDrivingTxRx* instance,
    SubGhzSpeakerState state) {
    furi_assert(instance);
    instance->speaker_state = state;
}

bool subghz_wardriving_txrx_load_decoder_by_name_protocol(
    SubGhzWarDrivingTxRx* instance,
    const char* name_protocol) {
    furi_assert(instance);
    furi_assert(name_protocol);
    bool res = false;
    subghz_wardriving_txrx_rx_pipeline_alloc(instance);
    instance->decoder_result =
        subghz_receiver_search_decoder_base_by_name(instance->receiver, name_protocol);
    if(instance->decoder_result) {
        res = true;
    }
    return res;
}

SubGhzProtocolDecoderBase* subghz_wardriving_txrx_get_decoder(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return instance->decoder_result;
}

bool subghz_wardriving_txrx_protocol_is_serializable(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(!instance->decoder_result) return false;
    return (instance->decoder_result->protocol->flag & SubGhzProtocolFlag_Save) ==
           SubGhzProtocolFlag_Save;
}

bool subghz_wardriving_txrx_protocol_is_transmittable(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(!instance->decoder_result) return false;
    const SubGhzProtocol* protocol = instance->decoder_result->protocol;
    return ((protocol->flag & SubGhzProtocolFlag_Send) == SubGhzProtocolFlag_Send) &&
           protocol->encoder->deserialize;
}

void subghz_wardriving_txrx_receiver_set_filter(
    SubGhzWarDrivingTxRx* instance,
    SubGhzProtocolFlag filter) {
    furi_assert(instance);
    instance->filter = filter;
    if(instance->receiver) subghz_receiver_set_filter(instance->receiver, filter);
}

void subghz_wardriving_txrx_set_rx_callback(
    SubGhzWarDrivingTxRx* instance,
    SubGhzReceiverCallback callback,
    void* context) {
    furi_assert(instance);
    instance->rx_callback = callback;
    instance->rx_callback_context = context;
    if(instance->receiver) subghz_receiver_set_rx_callback(instance->receiver, callback, context);
}

bool subghz_wardriving_txrx_radio_device_is_external_connected(
    SubGhzWarDrivingTxRx* instance,
    const char* name) {
    furi_assert(instance);

    bool is_connect = false;
    bool is_otg_enabled = furi_hal_power_is_otg_enabled();

    if(!is_otg_enabled) {
        subghz_wardriving_txrx_module_power(true);
    }

    const SubGhzDevice* device = subghz_devices_get_by_name(name);
    if(device) {
        is_connect = subghz_devices_is_connect(device);
    }

    if(!is_otg_enabled) {
        subghz_wardriving_txrx_module_power(false);
    }
    return is_connect;
}

bool subghz_wardriving_txrx_radio_device_is_lost(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return (instance->radio_device_type == SubGhzRadioDeviceTypeExternalCC1101) &&
           !subghz_devices_is_connect(instance->radio_device);
}

void subghz_wardriving_txrx_radio_device_drop_external(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(instance->radio_device_type != SubGhzRadioDeviceTypeInternal) {
        subghz_devices_end(instance->radio_device);
    }
    instance->radio_device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    instance->radio_device_type = SubGhzRadioDeviceTypeInternal;
}

SubGhzRadioDeviceType subghz_wardriving_txrx_radio_device_set(
    SubGhzWarDrivingTxRx* instance,
    SubGhzRadioDeviceType radio_device_type) {
    furi_assert(instance);

    if(radio_device_type == SubGhzRadioDeviceTypeExternalCC1101 &&
       subghz_wardriving_txrx_radio_device_is_external_connected(
           instance, SUBGHZ_DEVICE_CC1101_EXT_NAME)) {
        subghz_wardriving_txrx_module_power(true);
        instance->radio_device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_EXT_NAME);
        subghz_devices_begin(instance->radio_device);
        instance->radio_device_type = SubGhzRadioDeviceTypeExternalCC1101;
    } else {
        subghz_wardriving_txrx_module_power(false);
        subghz_wardriving_txrx_radio_device_drop_external(instance);
    }

    return instance->radio_device_type;
}

SubGhzRadioDeviceType subghz_wardriving_txrx_radio_device_get(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return instance->radio_device_type;
}

float subghz_wardriving_txrx_radio_device_get_rssi(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    return subghz_devices_get_rssi(instance->radio_device);
}

bool subghz_wardriving_txrx_radio_device_is_frequency_valid(
    SubGhzWarDrivingTxRx* instance,
    uint32_t frequency) {
    furi_assert(instance);
    return subghz_devices_is_frequency_valid(instance->radio_device, frequency);
}

void subghz_wardriving_txrx_reset_dynamic_and_custom_btns(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    if(instance->environment) subghz_environment_reset_keeloq(instance->environment);

    faac_slh_reset_prog_mode();

    subghz_custom_btns_reset();
}

SubGhzReceiver* subghz_wardriving_txrx_get_receiver(SubGhzWarDrivingTxRx* instance) {
    furi_assert(instance);
    subghz_wardriving_txrx_rx_pipeline_alloc(instance);
    return instance->receiver;
}

const char* subghz_wardriving_txrx_set_preset_internal(
    SubGhzWarDrivingTxRx* instance,
    uint32_t frequency,
    uint8_t index,
    uint8_t tx_power) {
    furi_assert(instance);

    //Grab the prset name.
    SubGhzSetting* setting = subghz_wardriving_txrx_get_setting(instance);
    const char* preset_name = subghz_setting_get_preset_name(setting, index);
    subghz_setting_set_default_frequency(setting, frequency);

    //Get the preset data now so we can set TX power.
    uint8_t* preset_data = subghz_setting_get_preset_data(setting, index);
    size_t preset_data_size = subghz_setting_get_preset_data_size(setting, index);

    //Edit TX power, if necessary.
    subghz_wardriving_txrx_set_tx_power(preset_data, preset_data_size, tx_power);

    //Set the Updated Preset.
    subghz_wardriving_txrx_set_preset(
        instance, preset_name, frequency, preset_data, preset_data_size);

    return preset_name;
}
