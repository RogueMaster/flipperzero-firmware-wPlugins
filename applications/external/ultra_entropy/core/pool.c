/* SPDX-License-Identifier: MIT */
#include "pool.h"

#include <string.h>

static void put_le32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static void put_le64(uint8_t* p, uint64_t v) {
    for(int i = 0; i < 8; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static void source_reset(PoolSource* s, uint8_t id) {
    static const char tag[] = "UE-src";
    sha256_init(&s->acc);
    sha256_update(&s->acc, tag, sizeof(tag) - 1);
    sha256_update(&s->acc, &id, 1);
    s->credit_mbits = 0;
    s->dirty = false;
}

static void main_reset(Pool* pool) {
    static const char tag[] = "UE-pool";
    uint8_t counter[8];
    put_le64(counter, pool->blocks);
    sha256_init(&pool->main);
    sha256_update(&pool->main, tag, sizeof(tag) - 1);
    sha256_update(&pool->main, counter, sizeof(counter));
    pool->main_credit_mbits = 0;
}

void pool_init(Pool* pool) {
    memset(pool, 0, sizeof(*pool));
    main_reset(pool);
    for(uint8_t i = 0; i < POOL_MAX_SOURCES; i++)
        source_reset(&pool->src[i], i);
}

void pool_flush(Pool* pool, uint8_t src) {
    if(src >= POOL_MAX_SOURCES) return;
    PoolSource* s = &pool->src[src];
    if(!s->dirty) return;

    const uint32_t credit = s->credit_mbits >= POOL_FLUSH_MBITS ? POOL_DIGEST_CREDIT_MBITS : 0;
    uint8_t digest[SHA256_DIGEST_SIZE];
    sha256_final(&s->acc, digest);

    uint8_t header[6] = {'S', src};
    put_le32(header + 2, credit);
    sha256_update(&pool->main, header, sizeof(header));
    sha256_update(&pool->main, digest, sizeof(digest));
    ue_memzero(digest, sizeof(digest));

    /* Saturate: one 256-bit block can never carry more than its size,
     * so credit past what a block needs is simply not counted. */
    uint32_t total = pool->main_credit_mbits + credit;
    pool->main_credit_mbits = total < pool->main_credit_mbits ? UINT32_MAX : total;
    s->credited_mbits_total += credit;
    source_reset(s, src);
}

void pool_add(Pool* pool, uint8_t src, const void* data, size_t len, uint32_t credit_mbits) {
    if(src >= POOL_MAX_SOURCES || len == 0) return;
    PoolSource* s = &pool->src[src];
    sha256_update(&s->acc, data, len);
    s->dirty = true;
    s->bytes_total += len;
    uint32_t total = s->credit_mbits + credit_mbits;
    s->credit_mbits = total < s->credit_mbits ? UINT32_MAX : total;
    if(s->credit_mbits >= POOL_FLUSH_MBITS) pool_flush(pool, src);
}

void pool_drop(Pool* pool, uint8_t src) {
    if(src >= POOL_MAX_SOURCES) return;
    PoolSource* s = &pool->src[src];
    if(s->dirty || s->credit_mbits) s->drops++;
    ue_memzero(&s->acc, sizeof(s->acc));
    source_reset(s, src);
}

bool pool_ready(const Pool* pool) {
    return pool->main_credit_mbits >= POOL_BLOCK_MBITS;
}

bool pool_take_block(Pool* pool, uint8_t out[POOL_BLOCK_SIZE]) {
    if(!pool_ready(pool)) return false;
    sha256_final(&pool->main, out);
    pool->blocks++;
    main_reset(pool);
    return true;
}

void pool_wipe(Pool* pool) {
    ue_memzero(pool, sizeof(*pool));
}
