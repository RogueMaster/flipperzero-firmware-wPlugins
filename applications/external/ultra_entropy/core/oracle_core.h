/*
 * Atomic Oracle core (github.com/jfoboss/flipper-atomic-oracle), unchanged:
 * turns decay timestamps into unbiased random numbers. Ultra Entropy uses
 * the sampler (rejection sampling, no modulo bias) for the screen outputs.
 * Pure C, no firmware dependencies, so it is unit-tested on the host.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define ORACLE_PENDING (-1)

/* Bits -> number in [0, range) by rejection sampling (no modulo bias). */
typedef struct {
    uint32_t range;
    uint8_t bits_needed;
    uint8_t bits_have;
    uint32_t acc;
    uint32_t raw_bits;
    uint32_t rejects;
} OracleSampler;

/* Intervals between decays -> random bits. */
typedef struct {
    bool have_pend;
    uint32_t pend;
} OracleExtractor;

uint8_t oracle_bits_for_range(uint32_t range);

void oracle_sampler_init(OracleSampler* s, uint32_t range);

/* Feed one bit. Returns ORACLE_PENDING or the accepted value in [0, range). */
int32_t oracle_sampler_feed(OracleSampler* s, uint32_t bit);

void oracle_extractor_reset(OracleExtractor* e);

/*
 * Feed the interval between two consecutive decays (timer ticks).
 * PURE (turbo=false): von Neumann comparison of two non-overlapping intervals,
 *   t1 < t2 -> 0, t1 > t2 -> 1, equal -> dropped. 0 or 1 bit per call.
 * TURBO (turbo=true): bits 2..5 of the interval, MSB first. 4 bits per call.
 * Writes bits to out[] and returns how many.
 */
uint8_t oracle_extract(OracleExtractor* e, uint32_t interval, bool turbo, uint8_t out[4]);

/* Pearson chi-square of a histogram against the uniform distribution. */
float oracle_chi2_uniform(const uint32_t* hist, uint32_t bins);
