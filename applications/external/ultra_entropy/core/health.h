/*
 * Continuous health tests, NIST SP 800-90B section 4.4, and the per-source
 * state machine built on them (startup test, failure, retry, disable).
 *
 * Entropy amounts are in milli-bits (1000 = 1 bit) so that fractional
 * per-sample estimates fit in integers.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define HEALTH_ALPHA_LOG2       20u /* false positive probability 2^-20 per test */
#define HEALTH_WINDOW_BINARY    1024u
#define HEALTH_WINDOW_NONBINARY 512u
#define HEALTH_STARTUP_SAMPLES  1024u

/* Repetition Count Test cutoff: C = 1 + ceil(20 / H). */
uint32_t health_rct_cutoff(uint32_t h_mbits);
/* Adaptive Proportion Test cutoff: C = 1 + CRITBINOM(W, 2^-H, 1 - 2^-20). */
uint32_t health_apt_cutoff(uint32_t h_mbits, uint32_t window);

typedef enum {
    HealthOk = 0,
    HealthFailRct,
    HealthFailApt,
} HealthResult;

typedef struct {
    uint32_t rct_cutoff;
    uint32_t apt_cutoff;
    uint32_t apt_window;

    bool rct_started;
    uint32_t rct_last;
    uint32_t rct_count;

    uint32_t apt_first;
    uint32_t apt_count;
    uint32_t apt_pos; /* 0 = next sample starts a window */
} HealthTest;

/* h_mbits: min-entropy per sample assumed by the tests. For sources that
 * get no entropy credit, pass a small nominal value: the tests then only
 * catch a stuck or badly broken source. */
void health_init(HealthTest* t, uint32_t h_mbits, bool binary);
/* Clear the running state, keep the cutoffs. */
void health_reset(HealthTest* t);
HealthResult health_feed(HealthTest* t, uint32_t sample);

/* ---- Source guard ---------------------------------------------------- */

#define GUARD_RETRY_MS     10000u
#define GUARD_STABLE_MS    60000u /* OK this long -> failure streak forgotten */
#define GUARD_MAX_FAILURES 3u

typedef enum {
    GuardStartup, /* running the startup test: samples mixed, not credited */
    GuardOk, /* samples credited */
    GuardFailed, /* waiting GUARD_RETRY_MS before a new startup test */
    GuardDisabled, /* GUARD_MAX_FAILURES in a row: off until app restart */
} GuardState;

typedef struct {
    HealthTest test;
    uint32_t h_mbits;
    bool binary;
    uint32_t credit_mbits; /* credit per sample once GuardOk */

    GuardState state;
    uint32_t startup_left;
    uint32_t failures; /* consecutive */
    uint32_t state_since_ms;
    HealthResult last_failure;
    uint32_t total_failures;
} SourceGuard;

void guard_init(
    SourceGuard* g,
    uint32_t h_mbits,
    bool binary,
    uint32_t credit_mbits,
    uint32_t now_ms);

/* Advance timers: Failed -> Startup after the retry delay. */
void guard_poll(SourceGuard* g, uint32_t now_ms);

/* Whether samples should be read and fed at all. */
bool guard_accepts(const SourceGuard* g);

#define GUARD_FAIL UINT32_MAX
/* Feed one raw sample. Returns its credit in milli-bits (0 during the
 * startup test), or GUARD_FAIL if a test just failed: the caller must then
 * drop everything this source contributed since its last flush. */
uint32_t guard_feed(SourceGuard* g, uint32_t sample, uint32_t now_ms);

const char* guard_state_name(GuardState s);
