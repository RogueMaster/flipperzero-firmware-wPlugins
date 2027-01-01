#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tones.h"

/* Thin layer over the Flipper's built-in CC1101. All calls must come from the
 * same thread. */
typedef struct Radio Radio;

typedef enum {
    RadioFilterVoice, /* 58 kHz, faster data filter: more treble and more noise */
    RadioFilterNarrow, /* 58 kHz: the clearest by ear in our tests */
    RadioFilterWide, /* the firmware's own preset, 270 kHz */
    RadioFilterCount,
} RadioFilter;

typedef enum {
    RadioSendOk,
    RadioSendNotAllowed, /* outside the send band, or refused by the firmware */
    RadioSendBusy, /* somebody else is using the channel */
    RadioSendNoRecording,
} RadioSendResult;

Radio* radio_alloc(void);
void radio_free(Radio* radio);

bool radio_can_receive(Radio* radio, uint32_t hz);

/* Start or retune reception. `clear` plays and records filtered speech;
 * without it the buzzer and the recording get the chip's raw output. */
void radio_receive(Radio* radio, uint32_t hz, RadioFilter filter, bool clear);
/* Stop whatever the radio is doing (receiving, recording or sending). */
void radio_stop(Radio* radio);

float radio_rssi(Radio* radio);

/* Follow the sender's exact frequency. Call regularly while receiving, with
 * `signal` true while somebody is talking. The offset that centred the last
 * signal is also used for sending, so that the same radio hears us well. */
void radio_follow(Radio* radio, bool signal);
int32_t radio_get_offset(Radio* radio);
void radio_set_offset(Radio* radio, int32_t offset_hz);

/* Connect or disconnect the received audio from the buzzer. */
void radio_sound(Radio* radio, bool on);

/* Record the channel being received. Only stretches with the gate open are kept. */
bool radio_record_start(Radio* radio);
void radio_record_gate(Radio* radio, bool open);
void radio_record_stop(Radio* radio);
/* Number of signal samples in the current or latest recording. */
size_t radio_record_samples(Radio* radio);
bool radio_has_recording(Radio* radio);

/* Both need the radio to be receiving on the channel first, so that it can
 * check that the channel is free. `seq` must stay valid until radio_stop(). */
RadioSendResult radio_send_tones(Radio* radio, ToneSequence* seq);
RadioSendResult radio_send_recording(Radio* radio);
bool radio_send_finished(Radio* radio);
