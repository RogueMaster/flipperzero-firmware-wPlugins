#include "signal.h"
#include <furi.h>
#include <furi_hal.h>
#include <lib/flipper_format/flipper_format.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <lib/subghz/transmitter.h>
#include <lib/subghz/types.h>
#include <stdatomic.h>
#include <string.h>

#define TAG                     "SocketRemote"
#define SR_FREQUENCY            433920000U /* 433.92 MHz */
#define SR_PRINCETON_NAME       "Princeton"
#define SR_PRINCETON_BIT_COUNT  24U
#define SR_PRINCETON_KEY_BYTES  sizeof(uint64_t)
#define SR_PRINCETON_CODEWORD_SIZE SR_PRINCETON_BIT_COUNT
#define SR_PRINCETON_TE         320U
#define SR_PRINCETON_GUARD_TIME 32U
#define SR_TX_TIMEOUT_MS        5000U
#define SR_TX_POLL_INTERVAL_MS  5U

static atomic_uint_least32_t sr_signal_repeat_count =
    ATOMIC_VAR_INIT(SR_SIGNAL_REPEAT_COUNT_MIN + 9U);

static const uint16_t channel_codes[SR_CHANNEL_COUNT] = {
    0x055U, /* A: 00 01 01 01 01 */
    0x115U, /* B: 01 00 01 01 01 */
    0x145U, /* C: 01 01 00 01 01 */
    0x151U, /* D: 01 01 01 00 01 */
    0x154U, /* E: 01 01 01 01 00 */
};
static const uint8_t command_codes[SR_COMMAND_COUNT] = {
    0x01U, /* ON: 00 01 */
    0x04U, /* OFF: 01 00 */
};

bool sr_validate_dips(uint8_t dips) {
    return dips < (1U << SR_DIP_COUNT);
}

bool sr_validate_channel_command(uint8_t channel, uint8_t command) {
    return channel < SR_CHANNEL_COUNT && command < SR_COMMAND_COUNT;
}

bool sr_set_signal_repeat_count(uint32_t repeat_count) {
    if(repeat_count < SR_SIGNAL_REPEAT_COUNT_MIN || repeat_count > SR_SIGNAL_REPEAT_COUNT_MAX)
        return false;

    atomic_store_explicit(
        &sr_signal_repeat_count, repeat_count, memory_order_relaxed);
    return true;
}

uint32_t sr_get_signal_repeat_count(void) {
    return atomic_load_explicit(&sr_signal_repeat_count, memory_order_relaxed);
}

bool sr_parse_dips(const char* text, uint8_t* dips) {
    if(!text || !dips || strlen(text) != SR_DIP_COUNT) return false;
    uint8_t parsed = 0;
    for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
        if(text[i] == 'L')
            continue;
        else if(text[i] == 'U')
            parsed |= (uint8_t)(1U << i);
        else
            return false;
    }
    *dips = parsed;
    return true;
}

bool sr_format_dips(uint8_t dips, char text[SR_DIP_TEXT_SIZE]) {
    if(!sr_validate_dips(dips) || !text) return false;
    for(uint8_t i = 0; i < SR_DIP_COUNT; i++)
        text[i] = ((dips >> i) & 1U) ? 'U' : 'L';
    text[SR_DIP_COUNT] = '\0';
    return true;
}

static bool parse_bit_value(const char* bits, uint8_t bit_count, uint16_t* value) {
    if(!bits || !value || bit_count > 16U) return false;
    uint16_t parsed = 0;
    for(uint8_t i = 0; i < bit_count; i++) {
        if(bits[i] != '0' && bits[i] != '1') return false;
        parsed = (uint16_t)((parsed << 1) | (bits[i] == '1'));
    }
    *value = parsed;
    return true;
}

bool sr_make_key_data(uint8_t dips, uint8_t ch, uint8_t cmd, uint64_t* key_data) {
    if(!key_data || !sr_validate_dips(dips) || ch >= SR_CHANNEL_COUNT ||
       cmd >= SR_COMMAND_COUNT)
        return false;

    uint16_t dip_code = 0U;
    for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
        uint16_t encoded_pair = ((dips >> i) & 1U) ? 0U : 1U;
        dip_code = (uint16_t)((dip_code << 2) | encoded_pair);
    }

    *key_data = ((uint64_t)dip_code << 14) | ((uint64_t)channel_codes[ch] << 4) |
                command_codes[cmd];
    return true;
}

bool sr_decode_key_data(
    uint64_t key_data,
    uint8_t* dips,
    uint8_t* channel,
    uint8_t* command) {
    if(!dips || !channel || !command || (key_data & ~UINT64_C(0xFFFFFF)) != 0)
        return false;

    uint16_t dip_code = (uint16_t)((key_data >> 14) & 0x3FFU);
    uint16_t channel_code = (uint16_t)((key_data >> 4) & 0x3FFU);
    uint8_t command_code = (uint8_t)(key_data & 0x0FU);

    uint8_t decoded_dips = 0;
    for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
        uint8_t pair =
            (uint8_t)((dip_code >> (2U * (SR_DIP_COUNT - i - 1U))) & 0x03U);
        if(pair == 0x00U)
            decoded_dips |= (uint8_t)(1U << i);
        else if(pair != 0x01U)
            return false;
    }

    uint8_t channel_index = 0;
    while(channel_index < SR_CHANNEL_COUNT &&
          channel_codes[channel_index] != channel_code)
        channel_index++;
    if(channel_index == SR_CHANNEL_COUNT) return false;

    uint8_t command_index = 0;
    while(command_index < SR_COMMAND_COUNT &&
          command_codes[command_index] != command_code)
        command_index++;
    if(command_index == SR_COMMAND_COUNT) return false;

    *dips = decoded_dips;
    *channel = channel_index;
    *command = command_index;
    return true;
}

bool sr_decode_codeword(const char* bits, uint8_t* dips, char* channel, uint8_t* command_index) {
    if(!bits || !dips || !channel || !command_index ||
       strlen(bits) != SR_PRINCETON_CODEWORD_SIZE)
        return false;

    uint8_t decoded_dips = 0;
    for(uint8_t i = 0; i < SR_DIP_COUNT; i++) {
        const char* dip_pair = bits + (i * 2U);
        if(dip_pair[0] != '0') return false;
        if(dip_pair[1] == '1') {
            continue;
        } else if(dip_pair[1] == '0') {
            decoded_dips |= (uint8_t)(1U << i);
        } else {
            return false;
        }
    }
    uint16_t decoded_channel;
    uint16_t decoded_command;
    if(!parse_bit_value(bits + 10, 10, &decoded_channel) ||
       !parse_bit_value(bits + 20, 4, &decoded_command))
        return false;

    uint8_t channel_index = 0;
    for(; channel_index < SR_CHANNEL_COUNT; channel_index++) {
        if(decoded_channel == channel_codes[channel_index]) break;
    }
    if(channel_index == SR_CHANNEL_COUNT) return false;

    uint8_t decoded_command_index = 0;
    for(; decoded_command_index < SR_COMMAND_COUNT; decoded_command_index++) {
        if(decoded_command == command_codes[decoded_command_index]) break;
    }
    if(decoded_command_index == SR_COMMAND_COUNT) return false;

    *dips = decoded_dips;
    *channel = (char)('A' + channel_index);
    /* Keep the decoder's command result numeric for indexed command lookup. */
    *command_index = decoded_command_index;
    return true;
}

bool sr_decode_princeton_symbol(uint32_t high_duration, uint32_t low_duration, char* bit) {
    if(!bit) return false;

    if(high_duration >= 180U && high_duration <= 450U && low_duration >= 700U &&
       low_duration <= 1400U) {
        *bit = '0';
        return true;
    }
    if(high_duration >= 700U && high_duration <= 1250U && low_duration >= 200U &&
       low_duration <= 600U) {
        *bit = '1';
        return true;
    }
    return false;
}

static bool raw_data_next_duration(
    const char* raw_data,
    size_t raw_data_size,
    size_t* offset,
    int32_t* duration,
    bool* has_duration) {
    while(*offset < raw_data_size &&
          (raw_data[*offset] == ' ' || raw_data[*offset] == '\t' ||
           raw_data[*offset] == '\n')) {
        (*offset)++;
    }
    if(*offset == raw_data_size) {
        *has_duration = false;
        return true;
    }

    bool negative = false;
    if(raw_data[*offset] == '-' || raw_data[*offset] == '+') {
        negative = raw_data[*offset] == '-';
        (*offset)++;
    }
    if(*offset == raw_data_size || raw_data[*offset] < '0' || raw_data[*offset] > '9')
        return false;

    uint32_t value = 0;
    uint32_t limit = negative ? UINT32_C(2147483648) : INT32_MAX;
    while(*offset < raw_data_size && raw_data[*offset] >= '0' &&
          raw_data[*offset] <= '9') {
        uint8_t digit = (uint8_t)(raw_data[*offset] - '0');
        if(value > (limit - digit) / 10U) return false;
        value = value * 10U + digit;
        (*offset)++;
    }
    if(*offset < raw_data_size && raw_data[*offset] != ' ' &&
       raw_data[*offset] != '\t' && raw_data[*offset] != '\n')
        return false;

    if(negative) {
        *duration = value == UINT32_C(2147483648) ? INT32_MIN : -(int32_t)value;
    } else {
        *duration = (int32_t)value;
    }
    *has_duration = true;
    return true;
}

static bool decode_princeton_frame(
    char bits[SR_PRINCETON_CODEWORD_SIZE + 1U],
    uint8_t bit_count,
    uint8_t* dips,
    uint8_t* channel,
    uint8_t* command) {
    if(bit_count != SR_PRINCETON_CODEWORD_SIZE) return false;
    bits[bit_count] = '\0';
    char decoded_channel;
    if(!sr_decode_codeword(bits, dips, &decoded_channel, command) ||
       decoded_channel < 'A' || decoded_channel > 'E')
        return false;

    *channel = (uint8_t)(decoded_channel - 'A');
    return *channel < SR_CHANNEL_COUNT;
}

bool sr_decode_raw_princeton(
    const char* raw_data,
    size_t raw_data_size,
    uint8_t* dips,
    uint8_t* channel,
    uint8_t* command) {
    if(!raw_data || raw_data_size == 0 || !dips || !channel || !command) return false;

    char bits[SR_PRINCETON_CODEWORD_SIZE + 1U] = {0};
    uint8_t bit_count = 0;
    uint32_t high_duration = 0;
    bool have_high = false;
    size_t offset = 0;

    while(offset < raw_data_size) {
        int32_t duration;
        bool has_duration;
        if(!raw_data_next_duration(
               raw_data, raw_data_size, &offset, &duration, &has_duration))
            return false;
        if(!has_duration) break;

        if(duration > 0) {
            if(have_high) {
                bit_count = 0;
                have_high = false;
            }
            high_duration = (uint32_t)duration;
            have_high = true;
            continue;
        }

        uint32_t low_duration = (uint32_t)(-(int64_t)duration);
        if(low_duration > 5000U) {
            if(decode_princeton_frame(bits, bit_count, dips, channel, command)) return true;
            bit_count = 0;
            have_high = false;
            continue;
        }
        if(!have_high) {
            bit_count = 0;
            continue;
        }

        char bit;
        if(sr_decode_princeton_symbol(high_duration, low_duration, &bit)) {
            if(bit_count == SR_PRINCETON_CODEWORD_SIZE) bit_count = 0;
            bits[bit_count++] = bit;
        } else {
            bit_count = 0;
        }
        have_high = false;
    }

    return decode_princeton_frame(bits, bit_count, dips, channel, command);
}

static bool transmit_cancel_requested(SrCancelCallback callback, void* context) {
    return callback && callback(context);
}

static void log_transmission_cancelled(void) {
    FURI_LOG_I(TAG, "Signal transmission cancelled");
}

static SrTransmitResult transmit_signal(
    const SubGhzDevice* device,
    SubGhzTransmitter* transmitter,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    uint32_t timeout_ms) {
    SrTransmitResult result = SrTransmitResultFailed;

    if(transmit_cancel_requested(cancel_callback, cancel_context)) {
        log_transmission_cancelled();
        return SrTransmitResultAborted;
    }
    if(!subghz_devices_start_async_tx(device, subghz_transmitter_yield, transmitter)) {
        FURI_LOG_E(TAG, "Sub-GHz transmission is not allowed in this region");
        return SrTransmitResultFailed;
    }

    uint32_t elapsed_ms = 0;
    while(!subghz_devices_is_async_complete_tx(device)) {
        if(transmit_cancel_requested(cancel_callback, cancel_context)) {
            result = SrTransmitResultAborted;
            break;
        }
        if(timeout_ms && elapsed_ms >= timeout_ms) break;

        uint32_t delay_ms = SR_TX_POLL_INTERVAL_MS;
        if(timeout_ms) {
            uint32_t remaining_ms = timeout_ms - elapsed_ms;
            if(delay_ms > remaining_ms) delay_ms = remaining_ms;
        }
        furi_delay_ms(delay_ms);
        elapsed_ms += delay_ms;
    }
    if(result != SrTransmitResultAborted) {
        if(subghz_devices_is_async_complete_tx(device))
            result = SrTransmitResultCompleted;
        else
            FURI_LOG_E(TAG, "Sub-GHz transmission timed out");
    }

    subghz_devices_stop_async_tx(device);
    if(result == SrTransmitResultCompleted)
        FURI_LOG_I(TAG, "Signal transmitted");
    else if(result == SrTransmitResultAborted)
        log_transmission_cancelled();
    return result;
}

static bool configure_princeton_transmitter(
    SubGhzTransmitter* transmitter,
    uint64_t key_data,
    uint32_t repeat_count) {
    FlipperFormat* format = flipper_format_string_alloc();
    if(!format) {
        FURI_LOG_E(TAG, "Failed to allocate Princeton signal data");
        return false;
    }

    uint32_t bit_count = SR_PRINCETON_BIT_COUNT;
    uint32_t te = SR_PRINCETON_TE;
    uint32_t guard_time = SR_PRINCETON_GUARD_TIME;
    uint8_t key_bytes[SR_PRINCETON_KEY_BYTES];
    for(size_t i = 0; i < sizeof(key_bytes); i++)
        key_bytes[sizeof(key_bytes) - i - 1U] = (uint8_t)(key_data >> (i * 8U));

    bool data_written =
        flipper_format_write_uint32(format, "Bit", &bit_count, 1) &&
        flipper_format_write_hex(
            format, "Key", key_bytes, (uint16_t)sizeof(key_bytes)) &&
        flipper_format_write_uint32(format, "TE", &te, 1) &&
        flipper_format_write_uint32(format, "Guard_time", &guard_time, 1) &&
        flipper_format_write_uint32(format, "Repeat", &repeat_count, 1);
    if(!data_written) {
        FURI_LOG_E(TAG, "Failed to write Princeton signal data");
        flipper_format_free(format);
        return false;
    }

    SubGhzProtocolStatus status = subghz_transmitter_deserialize(transmitter, format);
    flipper_format_free(format);
    if(status != SubGhzProtocolStatusOk) {
        FURI_LOG_E(TAG, "Failed to configure Princeton encoder: %d", (int)status);
        return false;
    }
    return true;
}

typedef struct {
    uint8_t channel;
    uint8_t command;
    uint32_t repeat_count;
    uint32_t timeout_ms;
    SrCancelCallback cancel_callback;
    void* cancel_context;
    SrRepeatCallback repeat_callback;
    void* repeat_context;
    SrProgressCallback progress_callback;
    void* progress_context;
    SrNextDipsCallback next_dips_callback;
    void* next_dips_context;
    SrDipsSentCallback dips_sent_callback;
    void* dips_sent_context;
} SrTransmitOptions;

static SrTransmitResult transmit_generated_values(
    const uint8_t* dips_values,
    uint8_t dips_count,
    const SrTransmitOptions* options) {
    if(!options ||
       (!options->next_dips_callback && (!dips_values || !dips_count)) ||
       !sr_validate_channel_command(options->channel, options->command) ||
       options->repeat_count < SR_SIGNAL_REPEAT_COUNT_MIN ||
       options->repeat_count > SR_SIGNAL_REPEAT_COUNT_MAX) {
        FURI_LOG_E(TAG, "Generated signal transmission rejected invalid arguments");
        return SrTransmitResultFailed;
    }
    if(!options->next_dips_callback) {
        for(uint8_t i = 0; i < dips_count; i++) {
            if(!sr_validate_dips(dips_values[i])) {
                FURI_LOG_E(TAG, "Generated signal transmission rejected invalid DIP value");
                return SrTransmitResultFailed;
            }
        }
    }

    SrTransmitResult result = SrTransmitResultFailed;
    bool devices_initialized = false;
    bool device_selected = false;
    bool charge_suppressed = false;
    SubGhzEnvironment* environment = NULL;
    SubGhzTransmitter* transmitter = NULL;
    const SubGhzDevice* device = NULL;

    environment = subghz_environment_alloc();
    if(!environment) {
        FURI_LOG_E(TAG, "Failed to allocate Sub-GHz environment");
        goto cleanup;
    }
    subghz_environment_set_protocol_registry(environment, &subghz_protocol_registry);
    transmitter = subghz_transmitter_alloc_init(environment, SR_PRINCETON_NAME);
    if(!transmitter) {
        FURI_LOG_E(TAG, "Princeton protocol encoder unavailable");
        goto cleanup;
    }

    subghz_devices_init();
    devices_initialized = true;
    device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!device) {
        FURI_LOG_E(TAG, "Internal Sub-GHz radio device unavailable");
        goto cleanup;
    }
    device_selected = true;
    if(!subghz_devices_is_frequency_valid(device, SR_FREQUENCY)) {
        FURI_LOG_E(TAG, "433.92 MHz is not valid for the internal radio");
        goto cleanup;
    }

    /* Configure the radio once; each DIP codeword reuses this session. */
    subghz_devices_reset(device);
    subghz_devices_load_preset(device, FuriHalSubGhzPresetOok650Async, NULL);
    if(!subghz_devices_set_frequency(device, SR_FREQUENCY)) {
        FURI_LOG_E(TAG, "Failed to set Sub-GHz transmit frequency");
        goto cleanup;
    }

    furi_hal_power_suppress_charge_enter();
    charge_suppressed = true;
    uint8_t completed = 0;
    uint8_t dips_index = 0;
    uint64_t total_repeats = 0;
    while(true) {
        if(transmit_cancel_requested(options->cancel_callback, options->cancel_context)) {
            result = SrTransmitResultAborted;
            break;
        }
        uint8_t dips;
        if(options->next_dips_callback) {
            if(!options->next_dips_callback(options->next_dips_context, &dips)) {
                result = SrTransmitResultCompleted;
                break;
            }
            if(!sr_validate_dips(dips)) {
                FURI_LOG_E(TAG, "DIP selector returned an invalid value");
                result = SrTransmitResultFailed;
                goto cleanup;
            }
        } else {
            if(dips_index >= dips_count) break;
            dips = dips_values[dips_index++];
        }
        uint64_t key_data;
        if(!sr_make_key_data(dips, options->channel, options->command, &key_data)) {
            FURI_LOG_E(TAG, "Failed to encode generated Princeton key");
            result = SrTransmitResultFailed;
            goto cleanup;
        }

        /*
         * The key, TE, and repeat count do not change while this button is
         * held. Configure the transmitter once per DIP value, not once per
         * repeated transmission set.
         */
        if(!configure_princeton_transmitter(
               transmitter, key_data, options->repeat_count)) {
            result = SrTransmitResultFailed;
            goto cleanup;
        }
        FURI_LOG_I(
            TAG,
            "Sending Princeton key 0x%06llX for DIP value %u on channel %c, command %s",
            (unsigned long long)key_data,
            dips,
            'A' + options->channel,
            options->command ? "OFF" : "ON");

        while(true) {
            if(options->repeat_callback &&
               !options->repeat_callback(options->repeat_context)) {
                FURI_LOG_I(
                    TAG,
                    "Signal transmission stopped after %llu repeats",
                    (unsigned long long)total_repeats);
                result = SrTransmitResultStopped;
                goto cleanup;
            }

            result = transmit_signal(
                device,
                transmitter,
                options->cancel_callback,
                options->cancel_context,
                options->timeout_ms);
            if(result != SrTransmitResultCompleted) goto cleanup;
            total_repeats += options->repeat_count;
            if(!options->repeat_callback) break;
        }

        completed++;
        if(options->dips_sent_callback)
            options->dips_sent_callback(options->dips_sent_context, dips);
        if(options->progress_callback)
            options->progress_callback(
                options->progress_context, completed, dips_count);
    }

cleanup:
    if(charge_suppressed) furi_hal_power_suppress_charge_exit();
    if(device_selected) {
        subghz_devices_sleep(device);
        subghz_devices_end(device);
    }
    if(devices_initialized) subghz_devices_deinit();
    if(transmitter) subghz_transmitter_free(transmitter);
    if(environment) subghz_environment_free(environment);

    return result;
}

SrTransmitResult sr_transmit_generated_range(
    uint8_t dips_start,
    uint8_t dips_end,
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrProgressCallback progress_callback,
    void* progress_context) {
    if(!sr_validate_channel_command(channel, command)) {
        FURI_LOG_E(TAG, "Generated signal transmission rejected invalid channel or command");
        return SrTransmitResultFailed;
    }
    if(!sr_validate_dips(dips_start) || !sr_validate_dips(dips_end) || dips_start > dips_end) {
        FURI_LOG_E(TAG, "Generated signal transmission rejected invalid DIP range");
        return SrTransmitResultFailed;
    }

    uint8_t dips_values[1U << SR_DIP_COUNT];
    uint8_t dips_count = 0;
    for(uint16_t dips = dips_start; dips <= dips_end; dips++)
        dips_values[dips_count++] = (uint8_t)dips;

    const SrTransmitOptions options = {
        .channel = channel,
        .command = command,
        .repeat_count = sr_get_signal_repeat_count(),
        .timeout_ms = SR_TX_TIMEOUT_MS,
        .cancel_callback = cancel_callback,
        .cancel_context = cancel_context,
        .progress_callback = progress_callback,
        .progress_context = progress_context,
    };
    return transmit_generated_values(dips_values, dips_count, &options);
}

SrTransmitResult sr_transmit_generated_controlled(
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrNextDipsCallback next_dips_callback,
    void* next_dips_context,
    SrDipsSentCallback dips_sent_callback,
    void* dips_sent_context) {
    if(!sr_validate_channel_command(channel, command) || !next_dips_callback) {
        FURI_LOG_E(TAG, "Controlled signal transmission rejected invalid arguments");
        return SrTransmitResultFailed;
    }

    const SrTransmitOptions options = {
        .channel = channel,
        .command = command,
        .repeat_count = sr_get_signal_repeat_count(),
        .timeout_ms = SR_TX_TIMEOUT_MS,
        .cancel_callback = cancel_callback,
        .cancel_context = cancel_context,
        .next_dips_callback = next_dips_callback,
        .next_dips_context = next_dips_context,
        .dips_sent_callback = dips_sent_callback,
        .dips_sent_context = dips_sent_context,
    };
    return transmit_generated_values(NULL, 0, &options);
}

SrTransmitResult sr_transmit_generated_matching(
    uint8_t dips_mask,
    uint8_t dips_value,
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrProgressCallback progress_callback,
    void* progress_context) {
    if(!sr_validate_channel_command(channel, command)) {
        FURI_LOG_E(TAG, "Generated signal transmission rejected invalid channel or command");
        return SrTransmitResultFailed;
    }
    const uint8_t valid_dips_mask = (uint8_t)((1U << SR_DIP_COUNT) - 1U);
    if((dips_mask & (uint8_t)~valid_dips_mask) ||
       (dips_value & (uint8_t)~dips_mask)) {
        FURI_LOG_E(TAG, "Generated signal transmission rejected invalid DIP filter");
        return SrTransmitResultFailed;
    }

    uint8_t dips_values[1U << SR_DIP_COUNT];
    uint8_t dips_count = 0;
    for(uint8_t dips = 0; dips < (1U << SR_DIP_COUNT); dips++) {
        if((dips & dips_mask) == dips_value) dips_values[dips_count++] = dips;
    }
    const SrTransmitOptions options = {
        .channel = channel,
        .command = command,
        .repeat_count = sr_get_signal_repeat_count(),
        .timeout_ms = SR_TX_TIMEOUT_MS,
        .cancel_callback = cancel_callback,
        .cancel_context = cancel_context,
        .progress_callback = progress_callback,
        .progress_context = progress_context,
    };
    return transmit_generated_values(dips_values, dips_count, &options);
}

SrTransmitResult sr_transmit_generated_while_held(
    uint8_t dips,
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrRepeatCallback repeat_callback,
    void* repeat_context) {
    if(!sr_validate_channel_command(channel, command)) {
        FURI_LOG_E(TAG, "Generated held transmission rejected invalid channel or command");
        return SrTransmitResultFailed;
    }
    if(!sr_validate_dips(dips)) {
        FURI_LOG_E(TAG, "Generated held transmission rejected invalid DIP value");
        return SrTransmitResultFailed;
    }
    if(!repeat_callback) {
        FURI_LOG_E(TAG, "Generated held transmission rejected missing repeat callback");
        return SrTransmitResultFailed;
    }

    const SrTransmitOptions options = {
        .channel = channel,
        .command = command,
        .repeat_count = sr_get_signal_repeat_count(),
        .timeout_ms = SR_TX_TIMEOUT_MS,
        .cancel_callback = cancel_callback,
        .cancel_context = cancel_context,
        .repeat_callback = repeat_callback,
        .repeat_context = repeat_context,
    };
    return transmit_generated_values(&dips, 1, &options);
}
