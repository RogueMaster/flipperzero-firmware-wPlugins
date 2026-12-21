/* S5: CPU cycle counter at asynchronous events. SPDX-License-Identifier: MIT
 *
 * DWT->CYCCNT counts core clock cycles (64 MHz) and stops while the core
 * sleeps, so the delta between two events is the CPU work done in between:
 * it depends on USB host polling, SD card latency, other threads and
 * interrupts. Mixed into the pool without credit; health tests watch the
 * low byte, where the jitter is.
 */
#include "sources.h"

#include <stm32wbxx.h>

void src_jitter_event(Sources* s, Pool* pool, uint32_t now_ms) {
    const uint32_t cyc = DWT->CYCCNT;
    const uint32_t delta = cyc - s->jitter_last_cyc;
    s->jitter_last_cyc = cyc;
    source_feed(s, pool, SrcJitter, delta, &delta, sizeof(delta), now_ms);
}
