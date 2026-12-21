/* SPDX-License-Identifier: MIT */
#include "health.h"

#include <string.h>

/* The SDK does not export libm to apps, so the APT cutoff uses these.
 * Accuracy is far beyond what an integer cutoff needs (~1e-15 relative). */
/* The firmware builds with -fsingle-precision-constant: plain literals
 * would be floats, so double constants carry an L suffix and a cast. */
#define UE_LN2   ((double)0.69314718055994530941723212145817657L)
#define UE_SQRT2 ((double)1.41421356237309504880168872420969808L)
#define UE_ONE   ((double)1)
#define UE_TWO   ((double)2)
#define UE_HALF  (UE_ONE / UE_TWO)

static double ue_ln(double x) {
    /* x = m * 2^e with m in [sqrt(1/2), sqrt(2)); ln m = 2 atanh((m-1)/(m+1)) */
    int e = 0;
    while(x >= UE_SQRT2) {
        x *= UE_HALF;
        e++;
    }
    while(x < UE_SQRT2 * UE_HALF) {
        x *= UE_TWO;
        e--;
    }
    const double z = (x - UE_ONE) / (x + UE_ONE);
    const double z2 = z * z;
    double term = z, sum = 0;
    for(int n = 1; n < 40; n += 2) {
        sum += term / n;
        term *= z2;
    }
    return UE_TWO * sum + e * UE_LN2;
}

static double ue_exp(double x) {
    if(x < (double)-745) return 0;
    /* x = n ln2 + r, |r| <= ln2 / 2 */
    int n = (int)(x / UE_LN2 + (x < 0 ? -UE_HALF : UE_HALF));
    const double r = x - n * UE_LN2;
    double term = UE_ONE, sum = UE_ONE;
    for(int i = 1; i < 25; i++) {
        term *= r / i;
        sum += term;
    }
    if(n < -1022) return 0; /* subnormal: far below any probability we compare */
    if(n > 1023) n = 1023;
    /* 2^n built from its IEEE 754 bits instead of n multiplications */
    uint64_t bits = (uint64_t)(n + 1023) << 52;
    double scale;
    memcpy(&scale, &bits, sizeof(scale));
    return sum * scale;
}

uint32_t health_rct_cutoff(uint32_t h_mbits) {
    if(h_mbits == 0) h_mbits = 1;
    uint32_t num = HEALTH_ALPHA_LOG2 * 1000u;
    return 1u + (num + h_mbits - 1u) / h_mbits;
}

uint32_t health_apt_cutoff(uint32_t h_mbits, uint32_t window) {
    if(h_mbits == 0) h_mbits = 1;
    const double lp = -(double)h_mbits / (double)1000 * UE_LN2; /* ln p, p = 2^-H */
    const double lq = ue_ln(UE_ONE - ue_exp(lp)); /* ln (1 - p) */
    const double alpha = ue_exp(-(double)HEALTH_ALPHA_LOG2 * UE_LN2);
    /* Smallest k with P(X > k) <= alpha, X ~ Binomial(window, p). The tail
     * is summed from the top so that tiny probabilities keep their
     * precision; ln C(window, k) is updated incrementally. */
    double log_binom = 0; /* ln C(window, window) */
    double tail = 0;
    uint32_t k = window;
    while(k > 0) {
        const double term = ue_exp(log_binom + (double)k * lp + (double)(window - k) * lq);
        if(tail + term > alpha) break; /* P(X > k-1) would exceed alpha */
        tail += term;
        /* C(W, k-1) = C(W, k) * k / (W - k + 1) */
        log_binom += ue_ln((double)k) - ue_ln((double)(window - k + 1));
        k--;
    }
    /* Now P(X > k) <= alpha < P(X > k - 1): CRITBINOM = k. */
    uint32_t cutoff = 1u + k;
    return cutoff > window ? window : cutoff;
}

void health_init(HealthTest* t, uint32_t h_mbits, bool binary) {
    t->rct_cutoff = health_rct_cutoff(h_mbits);
    t->apt_window = binary ? HEALTH_WINDOW_BINARY : HEALTH_WINDOW_NONBINARY;
    t->apt_cutoff = health_apt_cutoff(h_mbits, t->apt_window);
    health_reset(t);
}

void health_reset(HealthTest* t) {
    t->rct_started = false;
    t->rct_last = 0;
    t->rct_count = 0;
    t->apt_first = 0;
    t->apt_count = 0;
    t->apt_pos = 0;
}

HealthResult health_feed(HealthTest* t, uint32_t sample) {
    /* Repetition Count Test (4.4.1) */
    if(t->rct_started && sample == t->rct_last) {
        t->rct_count++;
        if(t->rct_count >= t->rct_cutoff) {
            t->rct_count = 1;
            return HealthFailRct;
        }
    } else {
        t->rct_started = true;
        t->rct_last = sample;
        t->rct_count = 1;
    }

    /* Adaptive Proportion Test (4.4.2) */
    if(t->apt_pos == 0) {
        t->apt_first = sample;
        t->apt_count = 1;
        t->apt_pos = 1;
    } else {
        if(sample == t->apt_first) {
            t->apt_count++;
            if(t->apt_count >= t->apt_cutoff) {
                t->apt_pos = 0;
                return HealthFailApt;
            }
        }
        t->apt_pos++;
        if(t->apt_pos >= t->apt_window) t->apt_pos = 0;
    }
    return HealthOk;
}

/* ---- Source guard ---------------------------------------------------- */

static void guard_enter(SourceGuard* g, GuardState s, uint32_t now_ms) {
    g->state = s;
    g->state_since_ms = now_ms;
    if(s == GuardStartup) {
        health_reset(&g->test);
        g->startup_left = HEALTH_STARTUP_SAMPLES;
    }
}

void guard_init(
    SourceGuard* g,
    uint32_t h_mbits,
    bool binary,
    uint32_t credit_mbits,
    uint32_t now_ms) {
    g->h_mbits = h_mbits;
    g->binary = binary;
    g->credit_mbits = credit_mbits;
    g->failures = 0;
    g->total_failures = 0;
    g->last_failure = HealthOk;
    health_init(&g->test, h_mbits, binary);
    guard_enter(g, GuardStartup, now_ms);
}

void guard_poll(SourceGuard* g, uint32_t now_ms) {
    if(g->state == GuardFailed && now_ms - g->state_since_ms >= GUARD_RETRY_MS) {
        guard_enter(g, GuardStartup, now_ms);
    } else if(g->state == GuardOk && g->failures && now_ms - g->state_since_ms >= GUARD_STABLE_MS) {
        g->failures = 0;
    }
}

bool guard_accepts(const SourceGuard* g) {
    return g->state == GuardStartup || g->state == GuardOk;
}

uint32_t guard_feed(SourceGuard* g, uint32_t sample, uint32_t now_ms) {
    if(!guard_accepts(g)) return 0;
    HealthResult r = health_feed(&g->test, sample);
    if(r != HealthOk) {
        g->last_failure = r;
        g->total_failures++;
        g->failures++;
        guard_enter(g, g->failures >= GUARD_MAX_FAILURES ? GuardDisabled : GuardFailed, now_ms);
        return GUARD_FAIL;
    }
    if(g->state == GuardStartup) {
        if(--g->startup_left == 0) guard_enter(g, GuardOk, now_ms);
        return 0;
    }
    return g->credit_mbits;
}

const char* guard_state_name(GuardState s) {
    switch(s) {
    case GuardStartup:
        return "START";
    case GuardOk:
        return "OK";
    case GuardFailed:
        return "FAIL";
    case GuardDisabled:
        return "OFF";
    }
    return "?";
}
