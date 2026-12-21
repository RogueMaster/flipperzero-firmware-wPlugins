/*
 * Types shared by the app's worker, its GUI and the screen emulator.
 * No firmware dependencies.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "../core/generator.h"
#include "../core/health.h"
#include "../core/kpim.h"
#include "../core/picks.h"
#include "../core/pool.h"
#include "../core/selftest.h"
#include "../sources/sources.h"

#include <stdbool.h>
#include <stdint.h>

/* ---- Settings ------------------------------------------------------------- */

typedef enum {
    OutUsb = 0,
    OutSd1M,
    OutSd16M,
    OutSd128M,
    OutRaw, /* raw samples of one source to the SD card */
    OutGamma, /* CryptoPro CSP external gamma set on the SD card */
    /* On the screen */
    OutKey,
    OutPassword,
    OutDiceware,
    OutDice,
    OutYesNo,
    OutCount,
} OutChoice;

/* Settings rows on the main screen */
typedef enum {
    RowOut = 0,
    RowMode, /* "Source" for a raw dump, the parameter of a screen output */
    RowRadio,
    RowIr,
    RowGeiger,
    RowClicks,
    RowWifi, /* Wi-Fi board: Auto / On / Off */
    RowWifiNoise, /* noise source on the board: Wi-Fi / ADC */
    RowCount,
} SettingsRow;

typedef struct {
    uint16_t magic;
    uint8_t out;
    uint8_t mode; /* GenMode */
    uint8_t radio; /* RadioFreq */
    uint8_t ir; /* IR manual mode on/off */
    uint8_t dump_src; /* SourceId for OutRaw */
    uint8_t geiger; /* GeigerMode */
    uint8_t clicks; /* click on every Geiger pulse */
    uint8_t esp; /* BoardMode */
    uint8_t esp_noise; /* EspMode */
    uint8_t key_fmt; /* KeyFormat */
    uint8_t pw_len; /* index into password_lengths */
    uint8_t dw_words; /* index into diceware_word_counts */
    uint8_t die; /* index into dice_sides */
    uint8_t gamma_keys; /* index into kpim_key_counts */
} Settings;

typedef enum {
    RunIdle,
    RunUsbWaitHost, /* port not opened on the computer */
    RunUsbBlocked, /* host opened the port but is not reading */
    RunActive,
    RunNoEntropy, /* the credited source is failed or disabled */
    RunDone,
    RunError,
    RunResult, /* a screen output is shown */
} RunState;

typedef struct {
    GuardState src_state[SrcCount];
    bool src_active[SrcCount];
    uint32_t src_drops[SrcCount];
    uint64_t src_samples[SrcCount];
    uint64_t src_credit_mbits[SrcCount];
    uint32_t pool_credit_mbits;
    uint64_t pool_blocks;
    bool drbg_seeded;
    uint32_t reseeds;
    RunState run;
    OutChoice out;
    GenMode mode;
    SourceId dump_src;
    uint64_t out_bytes; /* bytes, or dump symbols for OutRaw */
    uint64_t out_target;
    char file_name[40];
    GeigerState geiger;
    uint64_t geiger_pulses;
    uint32_t geiger_cpm;
    EspInfo esp;
    /* Screen output: the secret and its strength. Wiped when closed. */
    char result[112];
    uint32_t result_decibits;
} Stats;

#define RESULT_ERR_NO_LIST "no word list"

/* Screen outputs */
bool out_choice_screen(OutChoice out);

/* SD file size for an output choice, 0 for USB */
uint32_t out_choice_sd_mb(OutChoice out);
const char* out_choice_name(OutChoice out);
/* Can this settings row change while output runs? */
bool settings_row_live(SettingsRow row);

/* Everything the screen shows, copied under the app mutex. */
typedef struct {
    SelftestResult selftest;
    Stats stats;
    Settings settings;
    uint8_t row; /* focused settings row */
    uint32_t out_rate; /* bytes/s (symbols/s for a raw dump) */
    uint32_t credit_rate; /* credited bits/s */
} UiModel;

typedef struct Canvas Canvas;
void ui_draw(Canvas* canvas, const UiModel* m);
