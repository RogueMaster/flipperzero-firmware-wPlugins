/*
 * 5Ghost WiFi Lab — FAP V3-05 RF Signal Foxhunt Radar core implementation.
 *
 * Pure C11, zero Flipper SDK dependencies, zero sscanf, zero heap allocation.
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#include "signal_radar.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex_upper_char(char c) {
    if(c >= '0' && c <= '9') return (int)c;
    if(c >= 'a' && c <= 'f') return (int)(c - 'a' + 'A');
    if(c >= 'A' && c <= 'F') return (int)c;
    return -1;
}

static bool normalize_mac12(const char* src, char out12[13]) {
    if(!src || !out12) return false;
    size_t n = 0;
    for(const char* p = src; *p != '\0'; p++) {
        if(*p == ':' || *p == '-') continue;
        const int u = hex_upper_char(*p);
        if(u < 0 || n >= 12u) return false;
        out12[n++] = (char)u;
    }
    if(n != 12u) return false;
    out12[12] = '\0';
    return true;
}

static int8_t q8_round_to_i8(int16_t q8) {
    const int32_t rounded = (q8 >= 0) ? ((int32_t)q8 + 128) / 256 : ((int32_t)q8 - 128) / 256;
    if(rounded < -127) return -127;
    if(rounded > 0) return 0;
    return (int8_t)rounded;
}

bool g5_radar_state_init(
    G5RadarState* st,
    char kind,
    const char* mac,
    uint8_t channel,
    const char* label) {
    if(!st) return false;
    if(kind >= 'a' && kind <= 'z') kind = (char)(kind - 'a' + 'A');
    if(kind != 'W' && kind != 'S' && kind != 'B') return false;

    char mac12[13];
    if(!normalize_mac12(mac, mac12)) return false;

    memset(st, 0, sizeof(*st));
    st->kind = kind;
    memcpy(st->mac12, mac12, sizeof(mac12));
    st->channel = (kind == 'B') ? 0u : channel;
    if(label && label[0] != '\0') {
        size_t i = 0;
        for(; i < G5_RADAR_LABEL_MAX - 1u && label[i] != '\0'; i++) {
            const unsigned char ch = (unsigned char)label[i];
            st->label[i] = (ch >= 32u && ch < 127u) ? (char)ch : '?';
        }
        st->label[i] = '\0';
    } else {
        /* Fallback to last 6 hex of MAC when no SSID/name is available. */
        snprintf(st->label, sizeof(st->label), "..%s", st->mac12 + 6);
    }

    st->raw_rssi = G5_RADAR_NO_SAMPLE;
    st->ema_rssi = G5_RADAR_NO_SAMPLE;
    st->max_hold_rssi = G5_RADAR_NO_SAMPLE;
    st->last_age_ms = 9999u;
    st->has_signal = false;
    st->signal_lost = false;
    st->audio_mode = G5_RADAR_AUDIO_SOUND_VIBRO;
    for(uint8_t i = 0; i < G5_RADAR_HIST_LEN; i++) {
        st->hist[i] = G5_RADAR_NO_SAMPLE;
    }
    st->hist_head = 0u;
    st->hist_count = 0u;
    st->sec_ticks = 0u;
    st->sec_has_hit = false;
    st->sec_peak_rssi = G5_RADAR_NO_SAMPLE;
    return true;
}

bool g5_radar_format_cmd(const G5RadarState* st, char* out, size_t out_size) {
    if(!st || !out || out_size < 24u) return false;
    if(st->kind != 'W' && st->kind != 'S' && st->kind != 'B') return false;
    if(strlen(st->mac12) != 12u) return false;
    const int n = snprintf(
        out, out_size, "RADAR %c %s %u\n", st->kind, st->mac12, (unsigned)st->channel);
    return (n > 0 && (size_t)n < out_size);
}

bool g5_radar_parse_line(const char* line, G5RadarSample* out) {
    if(!line || !out) return false;
    if(strncmp(line, "RADAR:", 6) != 0) return false;

    const char* p = line + 6;
    char* end = NULL;

    /* Field 1: rssi ([-127..0]) */
    const long rssi_v = strtol(p, &end, 10);
    if(end == p || !end || *end != '|') return false;
    if(rssi_v < -127L || rssi_v > 0L) return false;

    /* Field 2: pkts ([0..65535]) */
    p = end + 1;
    if(*p < '0' || *p > '9') return false;
    const long pkts_v = strtol(p, &end, 10);
    if(end == p || !end || *end != '|') return false;
    if(pkts_v < 0L || pkts_v > 65535L) return false;

    /* Field 3: age_ms ([0..600000]) */
    p = end + 1;
    if(*p < '0' || *p > '9') return false;
    const long age_v = strtol(p, &end, 10);
    if(end == p || !end) return false;
    while(*end == ' ' || *end == '\r' || *end == '\n' || *end == '\t') end++;
    if(*end != '\0') return false;
    if(age_v < 0L || age_v > 600000L) return false;

    /* Reject contradictory active hit with invalid RSSI (0 or -127). */
    if(pkts_v > 0L && (rssi_v >= 0L || rssi_v < -115L)) return false;

    out->rssi = (int8_t)rssi_v;
    out->pkts = (uint16_t)pkts_v;
    out->age_ms = (uint32_t)age_v;
    return true;
}

static void push_hist_bucket(G5RadarState* st, int8_t val) {
    st->hist[st->hist_head] = val;
    st->hist_head = (uint8_t)((st->hist_head + 1u) % G5_RADAR_HIST_LEN);
    if(st->hist_count < G5_RADAR_HIST_LEN) st->hist_count++;
}

void g5_radar_ingest(G5RadarState* st, const G5RadarSample* sample) {
    if(!st || !sample) return;

    if(sample->pkts > 0u && sample->rssi < 0 && sample->rssi >= -115) {
        st->raw_rssi = sample->rssi;
        if(!st->has_signal || st->signal_lost) {
            /* Fast re-acquire on first hit or returning from signal-lost state. */
            st->ema_q8 = (int16_t)((int32_t)sample->rssi * 256);
        } else {
            /* Q8 EMA: alpha = 90/256 (~0.352), responsive yet suppresses multipath jitter. */
            const int32_t num =
                ((int32_t)sample->rssi * 256 * 90) + ((int32_t)st->ema_q8 * 166);
            st->ema_q8 = (int16_t)(num / 256);
        }
        st->ema_rssi = q8_round_to_i8(st->ema_q8);
        if(!st->has_signal || st->max_hold_rssi == G5_RADAR_NO_SAMPLE ||
           st->ema_rssi > st->max_hold_rssi) {
            st->max_hold_rssi = st->ema_rssi;
        }
        st->has_signal = true;
        st->signal_lost = false;
        st->last_age_ms = 0u;
        st->total_pkts += (uint32_t)sample->pkts;

        if(!st->sec_has_hit || st->ema_rssi > st->sec_peak_rssi) {
            st->sec_peak_rssi = st->ema_rssi;
        }
        st->sec_has_hit = true;
    } else {
        st->last_age_ms = sample->age_ms;
        /* Only mark LOST after at least one real signal was acquired; before first hit stay in WAIT. */
        if(st->has_signal && sample->age_ms >= G5_RADAR_LOST_AGE_MS) {
            st->signal_lost = true;
        }
    }

    st->sec_ticks++;
    if(st->sec_ticks >= G5_RADAR_SUBTICKS_PER_SEC) {
        int8_t bucket = G5_RADAR_NO_SAMPLE;
        if(st->sec_has_hit) {
            bucket = st->sec_peak_rssi;
        } else if(st->has_signal && !st->signal_lost) {
            /* Hold smooth reading across brief <3s quiet intervals so waveform stays continuous. */
            bucket = st->ema_rssi;
        }
        push_hist_bucket(st, bucket);
        st->sec_ticks = 0u;
        st->sec_has_hit = false;
        st->sec_peak_rssi = G5_RADAR_NO_SAMPLE;
    }
}

void g5_radar_reset_peak(G5RadarState* st) {
    if(!st) return;
    if(st->has_signal && !st->signal_lost) {
        st->max_hold_rssi = st->ema_rssi;
    } else {
        st->max_hold_rssi = G5_RADAR_NO_SAMPLE;
    }
}

void g5_radar_cycle_audio(G5RadarState* st) {
    if(!st) return;
    st->audio_mode = (uint8_t)((st->audio_mode + 1u) % G5_RADAR_AUDIO_COUNT);
}

const char* g5_radar_audio_tag(uint8_t audio_mode) {
    switch(audio_mode) {
    case G5_RADAR_AUDIO_SOUND_VIBRO:
        return "SND";
    case G5_RADAR_AUDIO_VIBRO_ONLY:
        return "VIB";
    case G5_RADAR_AUDIO_MUTE:
        return "MUTE";
    default:
        return "MUTE";
    }
}

uint8_t g5_radar_rssi_to_level(int8_t rssi) {
    if(rssi <= G5_RADAR_RSSI_MIN) return 0u;
    if(rssi >= G5_RADAR_RSSI_MAX) return 100u;
    const int shifted = (int)rssi - G5_RADAR_RSSI_MIN; /* 0..75 */
    const int span = G5_RADAR_RSSI_MAX - G5_RADAR_RSSI_MIN; /* 75 */
    const int lvl = (shifted * 100 + (span / 2)) / span;
    if(lvl < 0) return 0u;
    if(lvl > 100) return 100u;
    return (uint8_t)lvl;
}

void g5_radar_geiger_params(const G5RadarState* st, G5RadarGeiger* out) {
    if(!out) return;
    out->active = false;
    out->interval_ms = 900u;
    out->vibro_interval_ms = 900u;
    out->freq_hz = 700u;
    out->play_sound = false;
    out->play_vibro = false;
    if(!st || !st->has_signal || st->signal_lost) return;
    if(st->audio_mode == G5_RADAR_AUDIO_MUTE) return;

    const uint8_t lvl = g5_radar_rssi_to_level(st->ema_rssi);
    /* Non-linear Geiger cadence:
     *   Audio: 900ms (lvl=0) -> 360ms (lvl=50) -> 85ms  (lvl=100)
     *   Vibro: 900ms (lvl=0) -> 360ms (lvl=50) -> 110ms (lvl=100), monotonic (zero skip-beat aliasing) */
    uint32_t interval_ms;
    uint32_t vibro_ms;
    if(lvl <= 50u) {
        interval_ms = 900u - ((uint32_t)lvl * 540u) / 50u;
        vibro_ms = interval_ms;
    } else {
        interval_ms = 360u - ((uint32_t)(lvl - 50u) * 275u) / 50u;
        vibro_ms = 360u - ((uint32_t)(lvl - 50u) * 250u) / 50u;
    }
    if(interval_ms < 85u) interval_ms = 85u;
    if(vibro_ms < 110u) vibro_ms = 110u;

    const uint32_t freq_hz = 700u + ((uint32_t)lvl * 1700u) / 100u;

    out->active = true;
    out->interval_ms = (uint16_t)interval_ms;
    out->vibro_interval_ms = (uint16_t)vibro_ms;
    out->freq_hz = (uint16_t)freq_hz;
    out->play_sound = (st->audio_mode == G5_RADAR_AUDIO_SOUND_VIBRO);
    out->play_vibro =
        (st->audio_mode == G5_RADAR_AUDIO_VIBRO_ONLY) ||
        (st->audio_mode == G5_RADAR_AUDIO_SOUND_VIBRO && lvl >= 50u);
}

static uint8_t lerp_u8(uint8_t a, uint8_t b, uint32_t num, uint32_t den) {
    if(den == 0u) return b;
    const int32_t diff = (int32_t)b - (int32_t)a;
    const int32_t v = (int32_t)a + (diff * (int32_t)num) / (int32_t)den;
    if(v < 0) return 0u;
    if(v > 255) return 255u;
    return (uint8_t)v;
}

void g5_radar_led_rgb(uint8_t level, bool lost, uint8_t* r, uint8_t* g, uint8_t* b) {
    uint8_t rr = 0u, gg = 28u, bb = 140u;
    if(!lost && level > 0u) {
        const uint8_t lvl = (level > 100u) ? 100u : level;
        if(lvl <= 33u) {
            rr = 0u;
            gg = lerp_u8(75u, 235u, lvl, 33u);
            bb = 255u;
        } else if(lvl <= 50u) {
            rr = lerp_u8(0u, 20u, (uint32_t)(lvl - 33u), 17u);
            gg = lerp_u8(235u, 255u, (uint32_t)(lvl - 33u), 17u);
            bb = lerp_u8(255u, 80u, (uint32_t)(lvl - 33u), 17u);
        } else if(lvl <= 66u) {
            rr = lerp_u8(20u, 255u, (uint32_t)(lvl - 50u), 16u);
            gg = lerp_u8(255u, 200u, (uint32_t)(lvl - 50u), 16u);
            bb = lerp_u8(80u, 0u, (uint32_t)(lvl - 50u), 16u);
        } else {
            rr = 255u;
            gg = lerp_u8(200u, 18u, (uint32_t)(lvl - 66u), 34u);
            bb = lerp_u8(0u, 12u, (uint32_t)(lvl - 66u), 34u);
        }
    }
    if(r) *r = rr;
    if(g) *g = gg;
    if(b) *b = bb;
}

int8_t g5_radar_hist_at(const G5RadarState* st, uint8_t chrono_idx) {
    if(!st || chrono_idx >= G5_RADAR_HIST_LEN) return G5_RADAR_NO_SAMPLE;
    /* Right-align history so index 59 is always the newest completed 1s bucket. */
    if(st->hist_count < G5_RADAR_HIST_LEN) {
        const uint8_t pad = (uint8_t)(G5_RADAR_HIST_LEN - st->hist_count);
        if(chrono_idx < pad) return G5_RADAR_NO_SAMPLE;
        const uint8_t slot = (uint8_t)(chrono_idx - pad);
        return st->hist[slot];
    }
    const uint8_t slot = (uint8_t)((st->hist_head + chrono_idx) % G5_RADAR_HIST_LEN);
    return st->hist[slot];
}

int g5_radar_rssi_to_y(int8_t rssi, int top_y, int height) {
    if(height <= 1) return top_y;
    const uint8_t lvl = g5_radar_rssi_to_level(rssi);
    const int span = height - 1;
    const int dy = ((int)(100u - lvl) * span + 50) / 100;
    int y = top_y + dy;
    if(y < top_y) y = top_y;
    if(y > top_y + span) y = top_y + span;
    return y;
}
