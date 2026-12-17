#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SR_REMOTE_ROOT             "/ext/apps_data/socket_remote"
#define SR_DIP_COUNT               5
#define SR_DIP_TEXT_SIZE           (SR_DIP_COUNT + 1)
#define SR_CHANNEL_COUNT           5U
#define SR_COMMAND_COUNT           2U
#define SR_SIGNAL_REPEAT_COUNT_MIN 1U
#define SR_SIGNAL_REPEAT_COUNT_MAX 100U

typedef bool (*SrCancelCallback)(void* context);
typedef bool (*SrRepeatCallback)(void* context);
typedef void (*SrProgressCallback)(void* context, uint8_t completed, uint8_t total);
typedef bool (*SrNextDipsCallback)(void* context, uint8_t* dips);
typedef void (*SrDipsSentCallback)(void* context, uint8_t dips);

typedef enum {
    SrTransmitResultFailed,
    SrTransmitResultCompleted,
    SrTransmitResultAborted,
    SrTransmitResultStopped,
} SrTransmitResult;

/* DIP bit i represents position i: 0 is lower (L), 1 is upper (U). */
bool sr_validate_dips(uint8_t dips);
bool sr_validate_channel_command(uint8_t channel, uint8_t command);
bool sr_make_key_data(uint8_t dips, uint8_t channel, uint8_t command, uint64_t* key_data);
/*
 * Convert between a NUL-terminated persisted/displayed L/U string and the
 * bitmask. The input must contain exactly SR_DIP_COUNT characters.
 */
bool sr_parse_dips(const char* text, uint8_t* dips);
bool sr_format_dips(uint8_t dips, char text[SR_DIP_TEXT_SIZE]);
/*
 * Decode a 24-bit Princeton key using the same field layout as transmission
 * key generation. Channel and command are returned as indexes.
 */
bool sr_decode_key_data(uint64_t key_data, uint8_t* dips, uint8_t* channel, uint8_t* command);
/*
 * Decode a NUL-terminated 24-character Princeton codeword. The command index
 * is 0 for ON and 1 for OFF.
 */
bool sr_decode_codeword(const char* bits, uint8_t* dips, char* channel, uint8_t* command_index);
bool sr_decode_princeton_symbol(uint32_t high_duration, uint32_t low_duration, char* bit);
/* RAW_Data contains signed microsecond durations: positive high, negative low. */
bool sr_decode_raw_princeton(
    const char* raw_data,
    size_t raw_data_size,
    uint8_t* dips,
    uint8_t* channel,
    uint8_t* command);

/*
 * Cancel and repeat callbacks run on the transmission worker thread. They
 * must be non-blocking and thread-safe with respect to UI/application state.
 * A cancel callback returns true to abort; a repeat callback returns true to
 * continue. Progress callbacks also run on that thread and are called after
 * each successful DIP value.
 */
SrTransmitResult sr_transmit_generated_range(
    uint8_t dips_start,
    uint8_t dips_end,
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrProgressCallback progress_callback,
    void* progress_context);
/*
 * The DIP selector chooses each signal and returns false when transmission is
 * complete. The sent callback runs after each successfully transmitted DIP.
 */
SrTransmitResult sr_transmit_generated_controlled(
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrNextDipsCallback next_dips_callback,
    void* next_dips_context,
    SrDipsSentCallback dips_sent_callback,
    void* dips_sent_context);
SrTransmitResult sr_transmit_generated_matching(
    uint8_t dips_mask,
    uint8_t dips_value,
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrProgressCallback progress_callback,
    void* progress_context);
SrTransmitResult sr_transmit_generated_while_held(
    uint8_t dips,
    uint8_t channel,
    uint8_t command,
    SrCancelCallback cancel_callback,
    void* cancel_context,
    SrRepeatCallback repeat_callback,
    void* repeat_context);

/*
 * Configure the repeat count before starting a transmission. The new value is
 * captured by each transmission when it starts.
 */
bool sr_set_signal_repeat_count(uint32_t repeat_count);
uint32_t sr_get_signal_repeat_count(void);
