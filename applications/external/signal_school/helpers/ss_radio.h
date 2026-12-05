#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ss_decoder.h"

/* Receives with the built-in CC1101 and feeds a decoder. It has no transmit path. */
typedef struct SsRadio SsRadio;

SsRadio* ss_radio_alloc(SsDecoder* decoder);
void ss_radio_free(SsRadio* radio);

/* Starts listening, or retunes if already running. False if the radio is
 * unavailable or cannot reach the frequency. */
bool ss_radio_start(SsRadio* radio, uint32_t frequency_hz);
void ss_radio_stop(SsRadio* radio); /* does nothing when stopped */
bool ss_radio_is_running(const SsRadio* radio);
float ss_radio_get_rssi(const SsRadio* radio); /* only while running */
