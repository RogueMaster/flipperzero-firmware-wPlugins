/* Receive-only use of the internal CC1101. */
#pragma once

#include <furi.h>

#define RADIO_FREQUENCY_HZ  869618000u
#define RADIO_CAPTURE_WORDS 8192u

typedef struct Radio Radio;

/* Every pulse since an SF8 preamble was detected, in the format of lora.h.
 * It keeps growing until released or full. */
typedef struct {
    const uint16_t* pulses;
    size_t count;
    uint32_t duration_us;
    float rssi; /* at the preamble */
    bool full;
} RadioCapture;

Radio* radio_start(void);
void radio_stop(Radio* radio);
float radio_rssi(const Radio* radio);
uint32_t radio_overruns(const Radio* radio);
uint32_t radio_preambles(const Radio* radio, uint8_t sf); /* sf: 7 or 8 */

/* False when nothing is being captured. */
bool radio_capture_get(const Radio* radio, RadioCapture* out);
/* Drop the capture; the next preamble starts a new one. */
void radio_capture_release(Radio* radio);
