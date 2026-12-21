/* SPDX-License-Identifier: MIT */
#include "oracle_core.h"

uint8_t oracle_bits_for_range(uint32_t range) {
    uint8_t bits = 0;
    while(bits < 31 && (1u << bits) < range)
        bits++;
    return bits;
}

void oracle_sampler_init(OracleSampler* s, uint32_t range) {
    s->range = range;
    s->bits_needed = oracle_bits_for_range(range);
    s->bits_have = 0;
    s->acc = 0;
    s->raw_bits = 0;
    s->rejects = 0;
}

int32_t oracle_sampler_feed(OracleSampler* s, uint32_t bit) {
    if(s->range <= 1) return 0;
    s->raw_bits++;
    s->acc = (s->acc << 1) | (bit & 1u);
    s->bits_have++;
    if(s->bits_have < s->bits_needed) return ORACLE_PENDING;

    uint32_t value = s->acc;
    s->acc = 0;
    s->bits_have = 0;
    if(value < s->range) return (int32_t)value;
    s->rejects++; /* out of range: draw again */
    return ORACLE_PENDING;
}

void oracle_extractor_reset(OracleExtractor* e) {
    e->have_pend = false;
    e->pend = 0;
}

uint8_t oracle_extract(OracleExtractor* e, uint32_t interval, bool turbo, uint8_t out[4]) {
    if(turbo) {
        uint32_t nib = (interval >> 2) & 0x0Fu;
        for(int i = 0; i < 4; i++)
            out[i] = (uint8_t)((nib >> (3 - i)) & 1u);
        return 4;
    }
    if(!e->have_pend) {
        e->pend = interval;
        e->have_pend = true;
        return 0;
    }
    e->have_pend = false;
    if(e->pend == interval) return 0;
    out[0] = e->pend > interval ? 1 : 0;
    return 1;
}

float oracle_chi2_uniform(const uint32_t* hist, uint32_t bins) {
    uint32_t n = 0;
    for(uint32_t i = 0; i < bins; i++)
        n += hist[i];
    if(n == 0 || bins == 0) return 0.0f;
    float e = (float)n / (float)bins;
    float chi2 = 0.0f;
    for(uint32_t i = 0; i < bins; i++) {
        float d = (float)hist[i] - e;
        chi2 += d * d / e;
    }
    return chi2;
}
