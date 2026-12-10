#pragma once

#include "include/domain/dwi_corpus.h"

#define DWI_RECENT 8

typedef struct {
    uint32_t s[4];
    uint32_t sensor_events;
} DwiPool;

typedef struct {
    uint16_t last[DWI_PIECES][DWI_RECENT];
    uint8_t len[DWI_PIECES];
    uint8_t head[DWI_PIECES];
} DwiRecent;

void dwi_recent_init(DwiRecent* r);

void dwi_pool_init(DwiPool* p, uint32_t trng_seed);

/* XORs the sample into the state, advances it and counts one sensor event. */
void dwi_pool_mix(DwiPool* p, uint32_t sample);

/* Uniform in [0, n) by rejection sampling. The trng word is folded into the state first.
 * Returns 0 when n is 0. */
uint16_t dwi_pool_pick(DwiPool* p, uint32_t trng, uint16_t n);

/* Picks in [0, n) avoiding the last picks of the column, at most n - 1 of them so it always
 * terminates. Returns 0 when n is 0. Column must be below DWI_PIECES. */
uint16_t
    dwi_pick_fresh(DwiPool* p, DwiRecent* r, uint8_t column, uint32_t (*trng)(void), uint16_t n);
