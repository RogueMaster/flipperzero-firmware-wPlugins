/* Source bookkeeping shared by all sources. No firmware dependencies.
 * SPDX-License-Identifier: MIT */
#include "sources.h"

static const char* const short_names[SrcCount] =
    {"RNG", "JIT", "SUB", "RSI", "ADC", "IR", "GEI", "ESP", "WIF"};
static const char* const file_names[SrcCount] =
    {"rng", "jitter", "subghz", "rssi", "adc", "ir", "geiger", "esp32_rng", "esp32_wifi"};

static const uint32_t h_mbits[SrcCount] = {
    SRC_RNG_H_MBITS,
    SRC_JITTER_H_MBITS,
    SRC_SUBGHZ_H_MBITS,
    SRC_RSSI_H_MBITS,
    SRC_ADC_H_MBITS,
    SRC_IR_H_MBITS,
    SRC_GEIGER_H_MBITS,
    SRC_ESP_RNG_H_MBITS,
    SRC_ESP_WIFI_H_MBITS,
};

static const uint32_t credit_mbits[SrcCount] =
    {SRC_RNG_CREDIT_MBITS, 0, 0, 0, 0, 0, 0, SRC_ESP_RNG_CREDIT_MBITS, 0};

static const uint32_t freq_hz[RadioCount] = {0, 315000000u, 433920000u, 868350000u};
static const char* const freq_names[RadioCount] = {"Off", "315 MHz", "433.92", "868.35"};

uint32_t radio_freq_hz(RadioFreq f) {
    return f < RadioCount ? freq_hz[f] : 0;
}

const char* radio_freq_name(RadioFreq f) {
    return f < RadioCount ? freq_names[f] : "?";
}

Tim2Owner tim2_owner_for(RadioFreq f, bool ir_on) {
    if(ir_on) return Tim2Ir;
    if(f != RadioOff && f < RadioCount) return Tim2SubGhz;
    return Tim2Free;
}

const char* source_short_name(SourceId id) {
    return id < SrcCount ? short_names[id] : "?";
}

const char* source_file_name(SourceId id) {
    return id < SrcCount ? file_names[id] : "unknown";
}

void sources_init(Sources* s, uint32_t now_ms) {
    for(int i = 0; i < SrcCount; i++) {
        guard_init(&s->guard[i], h_mbits[i], false, credit_mbits[i], now_ms);
        s->active[i] = false;
        s->samples[i] = 0;
        s->drops[i] = 0;
    }
    /* S1 and S5 need no set-up: they run whenever the app does. */
    s->active[SrcRng] = true;
    s->active[SrcJitter] = true;
    s->jitter_last_cyc = 0;
    s->mix_last_flush_ms = now_ms;
    s->tap_src = RAW_TAP_OFF;
    s->tap_len = 0;
    s->tap_lost = 0;
}

void sources_set_active(Sources* s, Pool* pool, SourceId id, bool active, uint32_t now_ms) {
    if(id >= SrcCount || s->active[id] == active) return;
    s->active[id] = active;
    if(active) {
        guard_init(&s->guard[id], h_mbits[id], false, credit_mbits[id], now_ms);
    } else {
        pool_flush(pool, id);
    }
}

void sources_poll(Sources* s, Pool* pool, uint32_t now_ms) {
    for(int i = 0; i < SrcCount; i++)
        guard_poll(&s->guard[i], now_ms);
    if(now_ms - s->mix_last_flush_ms >= SRC_MIX_FLUSH_MS) {
        for(int i = 0; i < SrcCount; i++) {
            if(credit_mbits[i] == 0) pool_flush(pool, (uint8_t)i);
        }
        s->mix_last_flush_ms = now_ms;
    }
}

static void tap_put(Sources* s, const uint8_t* sym, size_t n) {
    if(s->tap_len + n > RAW_TAP_SIZE) {
        s->tap_lost += (uint32_t)n;
        return;
    }
    for(size_t i = 0; i < n; i++)
        s->tap[s->tap_len + i] = sym[i];
    s->tap_len += (uint32_t)n;
}

bool source_wide(SourceId id) {
    return id == SrcRng || id == SrcEspRng;
}

bool source_feed(
    Sources* s,
    Pool* pool,
    SourceId id,
    uint32_t health,
    const void* data,
    size_t len,
    uint32_t now_ms) {
    return source_feed_gated(s, pool, id, health, data, len, true, now_ms);
}

bool source_feed_gated(
    Sources* s,
    Pool* pool,
    SourceId id,
    uint32_t health,
    const void* data,
    size_t len,
    bool creditable,
    uint32_t now_ms) {
    if(id >= SrcCount) return false;
    if(s->tap_src == (int8_t)id) {
        if(source_wide(id)) {
            tap_put(s, data, len);
        } else {
            const uint8_t sym = (uint8_t)health;
            tap_put(s, &sym, 1);
        }
    }

    SourceGuard* g = &s->guard[id];
    if(!guard_accepts(g)) return false;
    const uint32_t credit = guard_feed(g, source_wide(id) ? health : (health & 0xFFu), now_ms);
    if(credit == GUARD_FAIL) {
        pool_drop(pool, id);
        return false;
    }
    pool_add(pool, id, data, len, creditable ? credit : 0u);
    s->samples[id]++;
    return true;
}

void sources_tap_start(Sources* s, SourceId id) {
    s->tap_src = id < SrcCount ? (int8_t)id : RAW_TAP_OFF;
    s->tap_len = 0;
    s->tap_lost = 0;
}

void sources_tap_stop(Sources* s) {
    s->tap_src = RAW_TAP_OFF;
    ue_memzero(s->tap, sizeof(s->tap));
    s->tap_len = 0;
}
