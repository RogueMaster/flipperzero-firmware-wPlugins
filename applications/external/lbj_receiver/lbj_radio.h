/** The receiver: CC1101 on the LBJ channel, pulses through the decoders, frames out. */
#pragma once

#include "protocol/lbj.h"

typedef struct LbjRadio LbjRadio;

/** Receiver filter and demodulator settings, narrowest first */
typedef enum {
    LbjRadioProfileNarrow, /**< 58 kHz filter, tuned for 1200 Bd: best range */
    LbjRadioProfileMedium, /**< 102 kHz filter: for transmitters that are off frequency */
    LbjRadioProfileWide, /**< 270 kHz filter, as general pager receivers use */
    LbjRadioProfileCount,
} LbjRadioProfile;

typedef struct {
    uint32_t sync_count; /**< POCSAG sync words seen */
    uint32_t codewords; /**< codewords that passed the error check */
    uint32_t frames; /**< LBJ frames delivered */
} LbjRadioStats;

/**
 * @param callback  called for every LBJ frame, from the receiver thread
 */
LbjRadio* lbj_radio_alloc(LbjFrameCallback callback, void* context);
void lbj_radio_free(LbjRadio* radio);

/**
 * Start receiving on 821.2375 MHz + trim_hz.
 * @return false if the firmware does not let the radio tune there
 */
bool lbj_radio_start(LbjRadio* radio, LbjRadioProfile profile, int32_t trim_hz);
void lbj_radio_stop(LbjRadio* radio);
bool lbj_radio_is_running(LbjRadio* radio);

/** True when an external CC1101 module on the GPIO header is in use. */
bool lbj_radio_is_external(LbjRadio* radio);

/** Signal strength in dBm right now. */
int16_t lbj_radio_get_rssi(LbjRadio* radio);

void lbj_radio_get_stats(LbjRadio* radio, LbjRadioStats* stats);
