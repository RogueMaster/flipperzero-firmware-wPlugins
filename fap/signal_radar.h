/*
 * 5Ghost WiFi Lab — FAP V3-05 RF Signal Foxhunt Radar core (pure C11).
 *
 * Zero Flipper SDK header dependencies so it compiles cleanly under both
 * ufbt (ARM Cortex-M4) and host clang (-std=c11 -Wall -Wextra -Werror -pedantic),
 * and stays ready for cross-platform reuse (Cardputer / USB probe).
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_SIGNAL_RADAR_H
#define G5_SIGNAL_RADAR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define G5_RADAR_HIST_LEN      60u   /* 60 seconds rolling waveform (1 sample/sec) */
#define G5_RADAR_NO_SAMPLE     (-127)
#define G5_RADAR_RSSI_MIN      (-95)
#define G5_RADAR_RSSI_MAX      (-20)
#define G5_RADAR_LOST_AGE_MS   3000u
#define G5_RADAR_SUBTICKS_PER_SEC 10u /* 10Hz RADAR: lines -> 1s history bucket */
#define G5_RADAR_LABEL_MAX     25u

typedef enum {
    G5_RADAR_AUDIO_SOUND_VIBRO = 0, /* Default: Geiger beep + near-field vibro */
    G5_RADAR_AUDIO_VIBRO_ONLY = 1,  /* Silent tactile Geiger pulse */
    G5_RADAR_AUDIO_MUTE = 2,        /* Visual + LED only */
    G5_RADAR_AUDIO_COUNT = 3
} G5RadarAudioMode;

typedef struct {
    int8_t rssi;      /* -127 if no signal yet, else [-115..-1] */
    uint16_t pkts;    /* matched frames in the 100ms window */
    uint32_t age_ms;  /* ms since last matched frame */
} G5RadarSample;

typedef struct {
    bool active;
    uint16_t interval_ms;       /* 85..900 ms Geiger audio cadence */
    uint16_t vibro_interval_ms; /* 110..900 ms independent vibro cadence */
    uint16_t freq_hz;           /* 700..2400 Hz pitch */
    bool play_sound;
    bool play_vibro;
} G5RadarGeiger;

typedef struct {
    char kind;       /* 'W' (AP), 'S' (STA), 'B' (BLE) */
    char mac12[13];  /* Uppercase 12-hex without colons */
    uint8_t channel; /* Wi-Fi channel (1..165) or 0 for BLE */
    char label[G5_RADAR_LABEL_MAX];

    int16_t ema_q8;        /* Fixed-point Q8 smoothed RSSI */
    int8_t raw_rssi;       /* Last observed window RSSI */
    int8_t ema_rssi;       /* Rounded integer EMA RSSI */
    int8_t max_hold_rssi;  /* Peak smoothed RSSI since entry or reset */
    uint32_t last_age_ms;
    uint32_t total_pkts;
    bool has_signal;
    bool signal_lost;

    uint8_t audio_mode; /* G5RadarAudioMode */

    /* 60-second rolling waveform ring buffer (oldest -> newest). */
    int8_t hist[G5_RADAR_HIST_LEN];
    uint8_t hist_head;  /* Next write index (0..59) */
    uint8_t hist_count; /* Valid entries written (0..60) */

    /* 1-second aggregator (accumulates 10 x 100ms samples). */
    uint8_t sec_ticks;
    bool sec_has_hit;
    int8_t sec_peak_rssi;
} G5RadarState;

/* Initialize radar state for target (strips ':' from mac and uppercases to 12 hex). */
bool g5_radar_state_init(
    G5RadarState* st,
    char kind,
    const char* mac,
    uint8_t channel,
    const char* label);

/* Format `RADAR <W|S|B> <MAC12> <ch>\n` command line. Returns true on success. */
bool g5_radar_format_cmd(const G5RadarState* st, char* out, size_t out_size);

/* Strict strtol parser for `RADAR:<rssi>|<pkts>|<age_ms>` (no sscanf). */
bool g5_radar_parse_line(const char* line, G5RadarSample* out);

/* Ingest one 10Hz telemetry sample: updates Q8 EMA, Max-Hold, lost flag & 60s ring. */
void g5_radar_ingest(G5RadarState* st, const G5RadarSample* sample);

/* Clear Max-Hold peak (resets to current EMA if live signal, else G5_RADAR_NO_SAMPLE). */
void g5_radar_reset_peak(G5RadarState* st);

/* Cycle audio mode: SND+VIB -> VIB -> MUTE -> SND+VIB. */
void g5_radar_cycle_audio(G5RadarState* st);
const char* g5_radar_audio_tag(uint8_t audio_mode);

/* Map RSSI [-95..-20 dBm] to normalized thermal level [0..100]. */
uint8_t g5_radar_rssi_to_level(int8_t rssi);

/* Compute Geiger tick cadence, pitch and sound/vibro flags from current state. */
void g5_radar_geiger_params(const G5RadarState* st, G5RadarGeiger* out);

/* Compute thermal RGB color (blue -> cyan -> green -> amber -> red) for Flipper LED. */
void g5_radar_led_rgb(uint8_t level, bool lost, uint8_t* r, uint8_t* g, uint8_t* b);

/* Read chronological history slot i in [0 .. G5_RADAR_HIST_LEN - 1] (0=oldest, 59=newest). */
int8_t g5_radar_hist_at(const G5RadarState* st, uint8_t chrono_idx);

/* Map RSSI into pixel Y within [top_y .. top_y + height - 1]. */
int g5_radar_rssi_to_y(int8_t rssi, int top_y, int height);

#ifdef __cplusplus
}
#endif

#endif /* G5_SIGNAL_RADAR_H */
