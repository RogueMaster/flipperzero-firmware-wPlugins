/*
 * Entropy sources of a bare Flipper.
 *
 *   S1 SrcRng    — STM32WB55 hardware RNG, credited
 *   S5 SrcJitter — CPU cycle counter (DWT) at asynchronous events
 *   S2 SrcSubGhz — CC1101 demodulator edges on band noise (TIM2)
 *   S3 SrcRssi   — CC1101 RSSI readings
 *   S4 SrcAdc    — ADC noise on the internal reference channel
 *   S6 SrcIr     — IR receiver timings, manual mode (TIM2)
 *   S7 SrcGeiger — intervals between Geiger board pulses (TIM17), optional
 *   S8 SrcEspRng — ESP32-S2 Wi-Fi board: its hardware RNG, over USART1, optional
 *   S9 SrcEspWifi — ESP32-S2 Wi-Fi board: RSSI and noise floor of received frames
 *
 * Only S1 is credited. The others are mixed in with zero credit: they are
 * insurance in case S1 is broken or backdoored, and their raw samples can
 * be dumped to the SD card for an ea_non_iid estimate.
 *
 * This header and sources.c have no firmware dependencies (host tests use
 * them). Hardware access lives in src_*.c and sources_hw.c.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "../core/health.h"
#include "../core/pool.h"
#include "geiger.h"
#include "esp_link.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SrcRng = 0,
    SrcJitter = 1,
    SrcSubGhz = 2,
    SrcRssi = 3,
    SrcAdc = 4,
    SrcIr = 5,
    SrcGeiger = 6,
    SrcEspRng = 7,
    SrcEspWifi = 8,
    SrcCount,
} SourceId;

/* S1: 0.5 bit of credit per output bit, i.e. 16 bits per 32-bit word.
 * The RNG output is conditioned inside the chip, so this is trust in the
 * vendor's design, kept at half to leave a margin. */
#define SRC_RNG_H_MBITS      16000u
#define SRC_RNG_CREDIT_MBITS 16000u

/* Uncredited sources. The nominal H only sets the health test cutoffs so
 * that a stuck source is noticed; it is not an entropy claim. RSSI repeats
 * a lot between neighbouring readings, so its nominal H is lower. */
#define SRC_JITTER_H_MBITS        500u
#define SRC_SUBGHZ_H_MBITS        500u
#define SRC_RSSI_H_MBITS          125u
#define SRC_ADC_H_MBITS           500u
#define SRC_IR_H_MBITS            500u
/* S7: the low byte of a 64 MHz interval between decays is close to
 * uniform, so the nominal H is higher. The architecture doc expects about
 * 8 bits per interval; it stays uncredited until an ea_non_iid estimate
 * from a real board backs that. */
#define SRC_GEIGER_H_MBITS        4000u
/* S8: 32-bit words of esp_fill_random, tested like S1. The plan is the
 * same 0.5 bit per bit as S1, and only for frames that pass the noise gate
 * (esp_rng_gate); until it is verified on a real board the credit is 0. */
#define SRC_ESP_RNG_H_MBITS       16000u
#define SRC_ESP_RNG_CREDIT_MBITS  0u
#define SRC_ESP_RNG_PLANNED_MBITS 16000u
/* S9: RSSI of received Wi-Fi frames, like S3 */
#define SRC_ESP_WIFI_H_MBITS      125u

/* Uncredited accumulators are flushed into the pool this often. */
#define SRC_MIX_FLUSH_MS 1000u

/* ---- Radio band and the TIM2 scheduler -------------------------------------- */

typedef enum {
    RadioOff = 0,
    Radio315,
    Radio433,
    Radio868,
    RadioCount,
} RadioFreq;

uint32_t radio_freq_hz(RadioFreq f);
const char* radio_freq_name(RadioFreq f);

/* TIM2 is the capture timer of both Sub-GHz async RX (S2) and the IR
 * receiver (S6), and the firmware crashes if it is enabled twice. Only one
 * of them owns it at a time: IR manual mode pauses S2 (RSSI keeps going). */
typedef enum {
    Tim2Free = 0,
    Tim2SubGhz,
    Tim2Ir,
} Tim2Owner;

Tim2Owner tim2_owner_for(RadioFreq f, bool ir_on);

/* What the hardware sources should be doing. */
typedef struct {
    RadioFreq radio;
    bool ir_on;
    GeigerMode geiger;
    BoardMode esp; /* Wi-Fi board: Auto / On / Off */
    uint8_t esp_noise; /* EspMode: Wi-Fi or ADC noise on the board */
} HwConfig;

/* ---- Raw dump ---------------------------------------------------------------- */

/* Samples per dump: the minimum ea_non_iid needs for a full estimate. */
#define RAW_DUMP_SYMBOLS 1000000u
#define RAW_TAP_SIZE     4096u
#define RAW_TAP_OFF      (-1)

/* ---- State ------------------------------------------------------------------- */

typedef struct {
    SourceGuard guard[SrcCount];
    bool active[SrcCount]; /* hardware running and delivering samples */
    uint64_t samples[SrcCount];
    uint32_t drops[SrcCount]; /* samples lost in interrupt buffers */
    uint32_t jitter_last_cyc;
    uint32_t mix_last_flush_ms;

    /* Raw tap: copies of one source's samples, taken before health tests,
     * for a dump. The worker empties it into a file. */
    int8_t tap_src; /* SourceId or RAW_TAP_OFF */
    uint32_t tap_len;
    uint32_t tap_lost;
    uint8_t tap[RAW_TAP_SIZE];

    void* hw; /* SourcesHw, firmware side */
} Sources;

const char* source_short_name(SourceId id); /* "RNG", "SUB", ... for the screen */
const char* source_file_name(SourceId id); /* "rng", "subghz", ... for dump files */

void sources_init(Sources* s, uint32_t now_ms);

/* Mark a source as running or stopped. Starting restarts its health tests;
 * stopping flushes what it has mixed so far. */
void sources_set_active(Sources* s, Pool* pool, SourceId id, bool active, uint32_t now_ms);

/* Retry failed sources, flush uncredited ones into the pool. */
void sources_poll(Sources* s, Pool* pool, uint32_t now_ms);

/* One raw sample of a source: tap it, run the health tests on `health`
 * (the low byte of the sample for every source but S1, the whole word for
 * S1), then mix `data` into the source's accumulator with the guard's
 * credit. Returns false if the source is not accepting samples right now
 * (failed, disabled, or failed on this one).
 *
 * The dump symbol is the low byte of `health`, or the 4 bytes of `data`
 * for S1, whose samples are 32-bit words. */
bool source_feed(
    Sources* s,
    Pool* pool,
    SourceId id,
    uint32_t health,
    const void* data,
    size_t len,
    uint32_t now_ms);

/* Same, with a per-sample credit gate: when `creditable` is false the
 * sample is tested and mixed but earns no credit (S8 frames that fail the
 * noise gate). */
bool source_feed_gated(
    Sources* s,
    Pool* pool,
    SourceId id,
    uint32_t health,
    const void* data,
    size_t len,
    bool creditable,
    uint32_t now_ms);

/* Sources whose sample is a whole 32-bit word (S1, S8): health tests on
 * the word, dumps of all 4 bytes. */
bool source_wide(SourceId id);

/* Raw tap control */
void sources_tap_start(Sources* s, SourceId id);
void sources_tap_stop(Sources* s);

/* ---- Hardware (firmware side) ------------------------------------------------- */

/* S1: read `words` 32-bit words into the pool. Returns false if the
 * source is not accepting samples right now (failed or disabled). */
bool src_rng_harvest(Sources* s, Pool* pool, uint32_t words, uint32_t now_ms);

/* S5: call on every asynchronous event (USB transfer done, SD write done,
 * thread wake-up). */
void src_jitter_event(Sources* s, Pool* pool, uint32_t now_ms);

/* Start the ADC, the radio/IR set-up and Geiger detection. Call from the
 * worker thread. */
void sources_hw_start(Sources* s, Pool* pool, const HwConfig* cfg, uint32_t now_ms);
/* Apply a new band, IR mode or Geiger mode. A new Geiger mode restarts
 * detection. */
void sources_hw_config(Sources* s, Pool* pool, const HwConfig* cfg, uint32_t now_ms);
/* Search for the Geiger board again ("no board" or "lost"). */
void sources_hw_geiger_retry(Sources* s, Pool* pool, uint32_t now_ms);
/* Release everything; the radio is put to sleep, 5 V restored. */
void sources_hw_stop(Sources* s, Pool* pool, uint32_t now_ms);
/* Drain interrupt buffers, read RSSI and the ADC when due, run Geiger
 * detection. Returns the number of new Geiger pulses (for clicks). */
uint32_t sources_hw_poll(Sources* s, Pool* pool, uint32_t now_ms);

/* Geiger detection state, for the screen. Idle if the hardware layer is
 * not running. */
GeigerState sources_hw_geiger_state(const Sources* s);
uint64_t sources_hw_geiger_pulses(const Sources* s);
uint32_t sources_hw_geiger_cpm(const Sources* s, uint32_t now_ms);

/* Wi-Fi board */
void sources_hw_esp_retry(Sources* s, Pool* pool, uint32_t now_ms);
typedef struct {
    LinkState state;
    EspHelloInfo hello;
    EspStatusInfo status;
    uint32_t rng_frames;
    uint32_t rng_gated; /* frames that passed the noise gate */
    uint32_t bad_frames; /* CRC or length errors */
} EspInfo;
void sources_hw_esp_info(const Sources* s, EspInfo* out);
