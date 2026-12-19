/*
 * 5Ghost WiFi Lab — Flipper FAP / evil_funnel
 * Pure C11 implementation (zero Furi OS dependencies).
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#include "evil_funnel.h"

#include <stdio.h>
#include <string.h>

static bool parse_u16_field(const char** cursor, const char* prefix, char delim, uint16_t* out) {
    const char* p = *cursor;
    size_t plen = strlen(prefix);
    if(strncmp(p, prefix, plen) != 0) return false;
    p += plen;

    if(*p < '0' || *p > '9') return false;
    uint32_t val = 0;
    while(*p >= '0' && *p <= '9') {
        val = val * 10u + (uint32_t)(*p - '0');
        if(val > G5_EVIL_FUNNEL_MAX_VAL) val = G5_EVIL_FUNNEL_MAX_VAL;
        p++;
    }

    if(delim != '\0') {
        if(*p != delim) return false;
        p++;
    } else {
        while(*p == '\r' || *p == '\n') p++;
        if(*p != '\0') return false;
    }

    *out = (uint16_t)val;
    *cursor = p;
    return true;
}

void g5_evil_funnel_reset(G5EvilFunnel* f) {
    if(!f) return;
    f->sta = 0u;
    f->hit = 0u;
    f->sub = 0u;
    f->has_stat = false;
}

bool g5_evil_parse_evstat(const char* line, G5EvilFunnel* out) {
    if(!line || !out) return false;
    if(strncmp(line, "EVSTAT:", 7) != 0) return false;

    const char* p = line + 7;
    uint16_t sta = 0u;
    uint16_t hit = 0u;
    uint16_t sub = 0u;

    if(!parse_u16_field(&p, "sta=", '|', &sta)) return false;
    if(!parse_u16_field(&p, "hit=", '|', &hit)) return false;
    if(!parse_u16_field(&p, "sub=", '\0', &sub)) return false;

    out->sta = sta;
    out->hit = hit;
    out->sub = sub;
    out->has_stat = true;
    return true;
}

bool g5_evil_funnel_apply_stat(
    G5EvilFunnel* cur,
    const G5EvilFunnel* next,
    uint32_t now_tick,
    bool* has_vibro,
    uint32_t* last_vibro_tick,
    uint32_t min_vibro_gap_ticks) {
    if(!cur || !next || !next->has_stat) return false;

    const uint16_t prev_sta = cur->sta;
    cur->sta = next->sta;
    cur->hit = next->hit;
    cur->sub = next->sub;
    cur->has_stat = true;

    if(next->sta > prev_sta) {
        if(!has_vibro || !last_vibro_tick) return true;
        if(!(*has_vibro) || (uint32_t)(now_tick - *last_vibro_tick) >= min_vibro_gap_ticks) {
            *has_vibro = true;
            *last_vibro_tick = now_tick;
            return true;
        }
    }
    return false;
}

void g5_evil_funnel_on_local_cred(G5EvilFunnel* cur) {
    if(!cur) return;
    if(cur->sub < G5_EVIL_FUNNEL_MAX_VAL) cur->sub++;
    if(cur->hit < cur->sub) cur->hit = cur->sub;
}

size_t g5_evil_format_dashboard(
    char* out,
    size_t cap,
    const G5EvilFunnel* funnel,
    const char* status_text,
    const char* creds_text) {
    if(!out || cap == 0) return 0;

    const unsigned sta = funnel ? (unsigned)funnel->sta : 0u;
    const unsigned hit = funnel ? (unsigned)funnel->hit : 0u;
    const unsigned sub = funnel ? (unsigned)funnel->sub : 0u;

    int n;
    if(creds_text && creds_text[0] != '\0') {
        n = snprintf(
            out,
            cap,
            "Cli:%u > Open:%u > Sub:%u\n--------------------\n%s",
            sta,
            hit,
            sub,
            creds_text);
    } else if(status_text && status_text[0] != '\0') {
        n = snprintf(
            out, cap, "Cli:%u > Open:%u > Sub:%u\n%s", sta, hit, sub, status_text);
    } else {
        n = snprintf(
            out,
            cap,
            "Cli:%u > Open:%u > Sub:%u\nWaiting for portal login.",
            sta,
            hit,
            sub);
    }

    if(n < 0) {
        out[0] = '\0';
        return 0;
    }
    if((size_t)n >= cap) {
        out[cap - 1] = '\0';
        return cap - 1;
    }
    return (size_t)n;
}
