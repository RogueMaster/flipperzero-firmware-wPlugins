/*
 * Entropy pool.
 *
 *   raw samples -> per-source SHA-256 accumulator (credit counted)
 *               -> main SHA-256 pool -> 256-bit full-entropy blocks
 *
 * A source accumulator is flushed into the main pool once it holds
 * POOL_FLUSH_MBITS of credit; its digest is credited 256 bits. Sources
 * without credit are flushed on a timer with zero credit: they can only
 * add unpredictability, never count towards output.
 *
 * The main pool emits a 256-bit block once it holds POOL_BLOCK_MBITS,
 * that is 256 + 64 bits: the margin SP 800-90C asks of a vetted
 * conditioning function for full-entropy output.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "sha256.h"

#include <stdbool.h>
#include <stdint.h>

#define POOL_MAX_SOURCES         12u
#define POOL_BLOCK_SIZE          32u
#define POOL_FLUSH_MBITS         320000u
#define POOL_DIGEST_CREDIT_MBITS 256000u
#define POOL_BLOCK_MBITS         320000u

typedef struct {
    Sha256 acc;
    uint32_t credit_mbits; /* in acc, not yet flushed */
    bool dirty; /* acc holds data not yet flushed */
    uint64_t bytes_total;
    uint64_t credited_mbits_total; /* credit this source moved into the pool */
    uint32_t drops; /* accumulator discarded after a health test failure */
} PoolSource;

typedef struct {
    Sha256 main;
    uint32_t main_credit_mbits;
    uint64_t blocks;
    PoolSource src[POOL_MAX_SOURCES];
} Pool;

void pool_init(Pool* pool);

/* Add raw bytes of one source with their credit (milli-bits). Flushes the
 * source into the main pool once it holds POOL_FLUSH_MBITS. Keep each
 * call's credit well under POOL_FLUSH_MBITS (feed sample by sample): a
 * flush credits at most POOL_DIGEST_CREDIT_MBITS. */
void pool_add(Pool* pool, uint8_t src, const void* data, size_t len, uint32_t credit_mbits);

/* Flush a source's pending data into the main pool. Its credit moves along
 * only if it reached POOL_FLUSH_MBITS; otherwise it is mixed uncredited.
 * Use on a timer for sources that never earn credit. */
void pool_flush(Pool* pool, uint8_t src);

/* Discard a source's pending data and credit (after a health test failure). */
void pool_drop(Pool* pool, uint8_t src);

bool pool_ready(const Pool* pool);

/* Emit one full-entropy block if the pool holds enough credit. */
bool pool_take_block(Pool* pool, uint8_t out[POOL_BLOCK_SIZE]);

void pool_wipe(Pool* pool);
