/*
 * 5Ghost WiFi Lab — Flipper FAP / reveal_feedback (pure C11, zero Furi headers)
 * Hidden-SSID predicate and DEAUTHSTAT:* live management-frame telemetry parsers
 * & 128x64 formatters. (Hidden-AP REVEAL removed in V3-08E-CLEAN.)
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_REVEAL_FEEDBACK_H
#define G5_REVEAL_FEEDBACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define G5_DEAUTH_STAT_MAX_VAL 99999u

typedef struct {
    uint32_t tx;
    uint32_t hits;
    uint32_t saq;
    bool has_stat;
} G5DeauthStat;

// Unified hidden-SSID check: NULL, "", or legacy "<empty>" -> true.
bool g5_ap_is_hidden(const char* ssid);

// Reset live deauth management-frame feedback counters.
void g5_deauth_stat_reset(G5DeauthStat* st);

// Strictly parse "DEAUTHSTAT:tx=<n>|hits=<m>|saq=<k>" (optional CR/LF).
// Returns false without mutating *out on malformed input.
bool g5_deauth_parse_stat(const char* line, G5DeauthStat* out);

// Format compact 128px AP-detail telemetry line (e.g. "Hit:4 SAQ:0 Tx:48" or "Hit:0 SAQ:6 PMF!").
size_t g5_deauth_format_detail_line(const G5DeauthStat* st, char* out, size_t cap);

// Format compact multi-AP banner title (e.g. "H:4 S:0", clamped <=9999 to keep
// clearance from right-aligned "Back=stop", or fallback "Deauth: 2 AP").
size_t g5_deauth_format_banner_title(
    const G5DeauthStat* st,
    int target_count,
    char* out,
    size_t cap);

#ifdef __cplusplus
}
#endif

#endif // G5_REVEAL_FEEDBACK_H
