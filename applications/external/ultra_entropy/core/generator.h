/*
 * Output generator on top of the pool.
 *
 * TRNG: bytes come straight from full-entropy pool blocks; nothing is
 *       produced while the pool lacks credit.
 * DRBG: HMAC_DRBG (SHA-256), instantiated from 1.5 pool blocks (256-bit
 *       entropy input + 128-bit nonce) and reseeded with every new pool
 *       block the caller makes available. It stops after
 *       GEN_DRBG_MAX_BYTES_PER_SEED without a reseed.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "hmac_drbg.h"
#include "pool.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GEN_DRBG_MAX_BYTES_PER_SEED (1024u * 1024u)
#define GEN_DRBG_CHUNK              4096u

typedef enum {
    GenModeTrng = 0,
    GenModeDrbg = 1,
} GenMode;

typedef struct {
    Pool* pool;

    uint8_t carry[POOL_BLOCK_SIZE]; /* unread tail of the last TRNG block */
    uint8_t carry_len;

    HmacDrbg drbg;
    uint8_t seed_stage[48];
    uint8_t seed_stage_len;
    uint32_t since_reseed;
    uint32_t reseeds;
} Generator;

void generator_init(Generator* g, Pool* pool);

/* Whether a read in this mode could produce output right now. */
bool generator_can_output(const Generator* g, GenMode mode);

/* Whether the DRBG is instantiated. */
bool generator_drbg_seeded(const Generator* g);

/* Fill up to len bytes. Returns how many were written (may be 0). */
size_t generator_read(Generator* g, GenMode mode, uint8_t* out, size_t len);

void generator_wipe(Generator* g);
