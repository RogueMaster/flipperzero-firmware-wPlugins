/* SPDX-License-Identifier: MIT */
#include "generator.h"
#include "sha256.h"

#include <string.h>

static const char personalization[] = "FlipperUltraEntropy/1";

void generator_init(Generator* g, Pool* pool) {
    memset(g, 0, sizeof(*g));
    g->pool = pool;
}

bool generator_drbg_seeded(const Generator* g) {
    return g->drbg.instantiated;
}

/* Feed the DRBG from the pool: instantiate once 48 bytes are staged, then
 * reseed with every further block. */
static void drbg_pull_entropy(Generator* g) {
    uint8_t block[POOL_BLOCK_SIZE];
    while(!g->drbg.instantiated && pool_take_block(g->pool, block)) {
        size_t take = sizeof(g->seed_stage) - g->seed_stage_len;
        if(take > sizeof(block)) take = sizeof(block);
        memcpy(g->seed_stage + g->seed_stage_len, block, take);
        g->seed_stage_len += (uint8_t)take;
        if(g->seed_stage_len == sizeof(g->seed_stage)) {
            hmac_drbg_instantiate(
                &g->drbg,
                g->seed_stage,
                32,
                g->seed_stage + 32,
                16,
                (const uint8_t*)personalization,
                sizeof(personalization) - 1);
            ue_memzero(g->seed_stage, sizeof(g->seed_stage));
            g->seed_stage_len = 0;
            g->since_reseed = 0;
        }
    }
    while(g->drbg.instantiated && pool_take_block(g->pool, block)) {
        hmac_drbg_reseed(&g->drbg, block, sizeof(block), NULL, 0);
        g->since_reseed = 0;
        g->reseeds++;
    }
    ue_memzero(block, sizeof(block));
}

bool generator_can_output(const Generator* g, GenMode mode) {
    if(mode == GenModeTrng) return g->carry_len > 0 || pool_ready(g->pool);
    if(pool_ready(g->pool)) return true; /* enough to seed or reseed */
    return g->drbg.instantiated && g->since_reseed < GEN_DRBG_MAX_BYTES_PER_SEED;
}

static size_t read_trng(Generator* g, uint8_t* out, size_t len) {
    size_t done = 0;
    while(done < len) {
        if(g->carry_len == 0) {
            if(!pool_take_block(g->pool, g->carry)) break;
            g->carry_len = POOL_BLOCK_SIZE;
        }
        size_t n = len - done;
        if(n > g->carry_len) n = g->carry_len;
        const uint8_t* src = g->carry + (POOL_BLOCK_SIZE - g->carry_len);
        memcpy(out + done, src, n);
        ue_memzero((void*)src, n);
        g->carry_len -= (uint8_t)n;
        done += n;
    }
    return done;
}

static size_t read_drbg(Generator* g, uint8_t* out, size_t len) {
    drbg_pull_entropy(g);
    if(!g->drbg.instantiated) return 0;
    size_t done = 0;
    while(done < len && g->since_reseed < GEN_DRBG_MAX_BYTES_PER_SEED) {
        size_t n = len - done;
        if(n > GEN_DRBG_CHUNK) n = GEN_DRBG_CHUNK;
        if(n > GEN_DRBG_MAX_BYTES_PER_SEED - g->since_reseed) {
            n = GEN_DRBG_MAX_BYTES_PER_SEED - g->since_reseed;
        }
        if(!hmac_drbg_generate(&g->drbg, out + done, n, NULL, 0)) break;
        done += n;
        g->since_reseed += (uint32_t)n;
    }
    return done;
}

size_t generator_read(Generator* g, GenMode mode, uint8_t* out, size_t len) {
    return mode == GenModeTrng ? read_trng(g, out, len) : read_drbg(g, out, len);
}

void generator_wipe(Generator* g) {
    ue_memzero(g, sizeof(*g));
}
