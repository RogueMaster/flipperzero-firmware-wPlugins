/*
 * 5Ghost WiFi Lab — Flipper FAP / reveal_feedback (pure C11, zero Furi headers)
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#include "reveal_feedback.h"

#include <stdio.h>
#include <string.h>

static bool parse_u32_span(const char* s, size_t len, uint32_t* out, uint32_t cap_val) {
    if(!s || len == 0 || !out) return false;
    uint64_t acc = 0;
    for(size_t i = 0; i < len; i++) {
        if(s[i] < '0' || s[i] > '9') return false;
        acc = acc * 10u + (uint64_t)(s[i] - '0');
        if(acc > cap_val) acc = cap_val;
    }
    *out = (uint32_t)acc;
    return true;
}

static size_t trim_eol_len(const char* s) {
    if(!s) return 0;
    size_t n = strlen(s);
    while(n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
    return n;
}

bool g5_ap_is_hidden(const char* ssid) {
    if(!ssid || ssid[0] == '\0') return true;
    if(strcmp(ssid, "<empty>") == 0) return true;
    return false;
}

void g5_deauth_stat_reset(G5DeauthStat* st) {
    if(!st) return;
    memset(st, 0, sizeof(*st));
}

bool g5_deauth_parse_stat(const char* line, G5DeauthStat* out) {
    if(!line || !out) return false;
    size_t len = trim_eol_len(line);
    if(len <= 11 || strncmp(line, "DEAUTHSTAT:", 11) != 0) return false;

    const char* p = line + 11;
    const char* end = line + len;
    const char* s1 = memchr(p, '|', (size_t)(end - p));
    if(!s1) return false;
    const char* s2 = memchr(s1 + 1, '|', (size_t)(end - (s1 + 1)));
    if(!s2) return false;
    if(memchr(s2 + 1, '|', (size_t)(end - (s2 + 1))) != NULL) return false;

    if((size_t)(s1 - p) <= 3 || strncmp(p, "tx=", 3) != 0) return false;
    if((size_t)(s2 - (s1 + 1)) <= 5 || strncmp(s1 + 1, "hits=", 5) != 0) return false;
    if((size_t)(end - (s2 + 1)) <= 4 || strncmp(s2 + 1, "saq=", 4) != 0) return false;

    uint32_t tx = 0, hits = 0, saq = 0;
    if(!parse_u32_span(p + 3, (size_t)(s1 - (p + 3)), &tx, G5_DEAUTH_STAT_MAX_VAL)) return false;
    if(!parse_u32_span(s1 + 6, (size_t)(s2 - (s1 + 6)), &hits, G5_DEAUTH_STAT_MAX_VAL))
        return false;
    if(!parse_u32_span(s2 + 5, (size_t)(end - (s2 + 5)), &saq, G5_DEAUTH_STAT_MAX_VAL))
        return false;

    out->tx = tx;
    out->hits = hits;
    out->saq = saq;
    out->has_stat = true;
    return true;
}

size_t g5_deauth_format_detail_line(const G5DeauthStat* st, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = '\0';
    if(!st || !st->has_stat) {
        int w = snprintf(out, cap, "Deauth TX... Hit:0 SAQ:0");
        return (w > 0) ? (((size_t)w >= cap) ? (cap - 1) : (size_t)w) : 0;
    }
    int w = 0;
    if(st->saq > 0) {
        w = snprintf(
            out,
            cap,
            "Hit:%lu SAQ:%lu PMF!",
            (unsigned long)st->hits,
            (unsigned long)st->saq);
    } else {
        w = snprintf(
            out,
            cap,
            "Hit:%lu SAQ:0 Tx:%lu",
            (unsigned long)st->hits,
            (unsigned long)st->tx);
    }
    if(w <= 0) {
        out[0] = '\0';
        return 0;
    }
    return ((size_t)w >= cap) ? (cap - 1) : (size_t)w;
}

size_t g5_deauth_format_banner_title(
    const G5DeauthStat* st,
    int target_count,
    char* out,
    size_t cap) {
    if(!out || cap == 0) return 0;
    int w = 0;
    if(st && st->has_stat) {
        const unsigned long h = (st->hits > 9999u) ? 9999ul : (unsigned long)st->hits;
        const unsigned long s = (st->saq > 9999u) ? 9999ul : (unsigned long)st->saq;
        w = snprintf(out, cap, "H:%lu S:%lu", h, s);
    } else {
        w = snprintf(out, cap, "Deauth: %d AP", target_count);
    }
    if(w <= 0) {
        out[0] = '\0';
        return 0;
    }
    return ((size_t)w >= cap) ? (cap - 1) : (size_t)w;
}
