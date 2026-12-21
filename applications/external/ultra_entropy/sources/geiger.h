/*
 * S7: Geiger counter board, the firmware-free part.
 *
 * The board pulls pin A7 (PA7) low on every particle. TIM17 runs at
 * 64 MHz and latches its 16-bit counter on the falling edge (input
 * capture, TIM17_CH1 on PA7, alternate function 14); its update interrupt
 * counts overflows, which extend the capture to a 64-bit timestamp. The
 * interval between two pulses is the sample.
 *
 * Board detection, setting Auto / On / Off:
 *   Auto: turn 5 V on, listen up to GEIGER_SEARCH_MS. No pulse: "no
 *         board", 5 V back off, S7 out of the accounting until a retry.
 *   On:   listen for as long as the app runs, never give up.
 *   Off:  do not touch A7 or 5 V.
 * A board that was found and then goes quiet for GEIGER_LOST_MS is
 * "lost": the app keeps listening, and the next pulse brings it back.
 *
 * This file and geiger.c have no firmware dependencies: the timestamp
 * extension, the glitch filter and the detection state machine are
 * tested on the host.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define GEIGER_TIMER_HZ     64000000u
/* Pulses closer than 20 us to the previous one are ringing of the same
 * discharge, as in Atomic Oracle. */
#define GEIGER_GLITCH_TICKS (64u * 20u)
/* At 15 pulses a minute of background, missing a connected board for
 * 30 s has probability e^-7.5, about 0.06 %. */
#define GEIGER_SEARCH_MS    30000u
#define GEIGER_LOST_MS      180000u

typedef enum {
    GeigerAuto = 0,
    GeigerOn,
    GeigerOff,
    GeigerModeCount,
} GeigerMode;

typedef enum {
    GeigerIdle, /* mode Off */
    GeigerSearching, /* listening, no pulse yet */
    GeigerConnected, /* pulses seen */
    GeigerNoBoard, /* Auto gave up; 5 V and the timer are off */
    GeigerLost, /* was connected, quiet for GEIGER_LOST_MS; still listening */
    GeigerBusy, /* TIM17 is taken by someone else; hardware not started */
} GeigerState;

typedef enum {
    GeigerPulseFirst, /* first pulse since listening started: no interval yet */
    GeigerPulseInterval, /* *interval is valid */
    GeigerPulseGlitch, /* too close to the previous pulse, dropped */
} GeigerPulse;

typedef struct {
    GeigerMode mode;
    GeigerState state;
    uint32_t state_since_ms;
    uint32_t listen_since_ms;
    uint32_t last_pulse_ms;
    bool have_last;
    uint64_t last_ts;
    uint64_t pulses; /* accepted pulses since listening started */
    uint32_t glitches;
} GeigerDetect;

const char* geiger_mode_name(GeigerMode m);

/* 64-bit timestamp from the overflow count and a 16-bit capture. The ISR
 * reads the status register once; if an overflow is pending in it that
 * the ISR has not counted yet, and the capture is in the lower half of
 * the range, the capture came after that overflow. */
uint64_t geiger_extend(uint32_t overflows, uint16_t capture, bool overflow_pending);

/* Start or restart detection for a mode. */
void geiger_init(GeigerDetect* g, GeigerMode mode, uint32_t now_ms);

/* Retry: a "no board" or "lost" board is searched for again. */
void geiger_retry(GeigerDetect* g, uint32_t now_ms);

/* Whether the hardware (5 V, TIM17, A7) should be on in this state. */
bool geiger_listening(const GeigerDetect* g);

/* Whether S7 is a running source in this state (its samples are fed). */
bool geiger_source_active(const GeigerDetect* g);

/* The hardware could not be started: TIM17 is in use. */
void geiger_set_busy(GeigerDetect* g, uint32_t now_ms);

/* Hardware stopped listening: the next pulse cannot form an interval
 * with the last one. */
void geiger_forget_last(GeigerDetect* g);

/* A captured pulse with its 64-bit timestamp. */
GeigerPulse geiger_pulse(GeigerDetect* g, uint64_t ts, uint32_t now_ms, uint64_t* interval);

/* Timeouts: Searching -> NoBoard (Auto only), Connected -> Lost. */
void geiger_poll(GeigerDetect* g, uint32_t now_ms);

/* Average counts per minute since listening started, 0 if unknown. */
uint32_t geiger_cpm(const GeigerDetect* g, uint32_t now_ms);
