/* S1: STM32WB55 hardware RNG. SPDX-License-Identifier: MIT */
#include "sources.h"

#include <furi_hal_random.h>

#define RNG_BATCH_WORDS 64u

bool src_rng_harvest(Sources* s, Pool* pool, uint32_t words, uint32_t now_ms) {
    uint32_t buf[RNG_BATCH_WORDS];
    bool ok = true;
    while(words && ok) {
        if(!guard_accepts(&s->guard[SrcRng])) {
            ok = false;
            break;
        }
        uint32_t n = words < RNG_BATCH_WORDS ? words : RNG_BATCH_WORDS;
        furi_hal_random_fill_buf((uint8_t*)buf, n * sizeof(uint32_t));
        for(uint32_t i = 0; i < n && ok; i++) {
            ok = source_feed(s, pool, SrcRng, buf[i], &buf[i], sizeof(buf[i]), now_ms);
        }
        words -= n;
    }
    ue_memzero(buf, sizeof(buf));
    return ok;
}
