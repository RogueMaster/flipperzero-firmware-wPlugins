/*
 * 5Ghost WiFi Lab — Flipper FAP / evil_funnel
 * Pure C11 (zero Furi OS headers) captive-portal funnel parser, new-client
 * haptic trigger gate, and 128x64 TextBox dashboard formatter.
 *
 * Copyright (c) 2026 PINGEQUA. Clean-room original.
 */
#ifndef G5_EVIL_FUNNEL_H
#define G5_EVIL_FUNNEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define G5_EVIL_FUNNEL_MAX_VAL 9999u

typedef struct {
    uint16_t sta;       // Connected SoftAP clients ("Clients")
    uint16_t hit;       // Portal page opens ("Opened")
    uint16_t sub;       // Captured credential submissions ("Submitted")
    bool has_stat;      // True once at least one EVSTAT: line was received
} G5EvilFunnel;

void g5_evil_funnel_reset(G5EvilFunnel* f);

// Strictly parse "EVSTAT:sta=<n>|hit=<m>|sub=<k>" (optional trailing CR/LF).
// Returns false without mutating *out on malformed input.
bool g5_evil_parse_evstat(const char* line, G5EvilFunnel* out);

// Apply incoming firmware EVSTAT snapshot to *cur.
// Returns true iff sta strictly increased and the haptic throttle window allows
// a short new-client join pulse.
bool g5_evil_funnel_apply_stat(
    G5EvilFunnel* cur,
    const G5EvilFunnel* next,
    uint32_t now_tick,
    bool* has_vibro,
    uint32_t* last_vibro_tick,
    uint32_t min_vibro_gap_ticks);

// Local fallback counter when an EV: credential arrives before/without EVSTAT:.
void g5_evil_funnel_on_local_cred(G5EvilFunnel* cur);

// Format the complete Evil Portal dashboard text for Flipper TextBox:
//   Line 1: "Cli:<n> > Open:<m> > Sub:<k>"
//   Body:   captured credentials (separated by divider) or status_text.
// Always NUL-terminates when cap > 0; returns written length (excluding NUL).
size_t g5_evil_format_dashboard(
    char* out,
    size_t cap,
    const G5EvilFunnel* funnel,
    const char* status_text,
    const char* creds_text);

#ifdef __cplusplus
}
#endif

#endif // G5_EVIL_FUNNEL_H
