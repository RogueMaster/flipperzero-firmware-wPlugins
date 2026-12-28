/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "cp_player.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_interrupt.h>
#include <stm32wbxx_ll_tim.h>

/* The sample rate is 64 MHz / ((arr + 1) * (rcr + 1)); the carrier is 64 MHz / 3187 = 20.08 kHz, as
 * on the toy's own reader. */
#define PWM_ARR 3186

#define RING  4096 /* samples, a power of 2: 0.2 s at 20 kHz, 0.4 s at 10 kHz */
#define BLOCK 256 /* refill this many at a time */

typedef struct {
    uint8_t* ring;
    volatile uint32_t w, r; /* samples written and played */
    volatile bool end; /* no more to come */
    volatile uint32_t late; /* samples that weren't ready in time */
} Player;

static void player_isr(void* ctx) {
    Player* p = ctx;
    if(!LL_TIM_IsActiveFlag_UPDATE(TIM16)) return;
    LL_TIM_ClearFlag_UPDATE(TIM16);
    const uint32_t r = p->r;
    if(r != p->w) {
        LL_TIM_OC_SetCompareCH1(TIM16, ((uint32_t)p->ring[r % RING] * (PWM_ARR + 1)) >> 8);
        p->r = r + 1;
    } else if(p->end) {
        LL_TIM_OC_SetCompareCH1(TIM16, 0);
    } else
        p->late++; /* holds the last level */
}

/* Fills the ring as far as whole blocks fit. */
static void refill(Player* p, CpPcm read, void* ctx) {
    while(!p->end && RING - (p->w - p->r) >= BLOCK) {
        const uint32_t n = read(ctx, p->ring + p->w % RING, BLOCK);
        p->w += n;
        if(n < BLOCK) p->end = true;
    }
}

bool cp_player_play(CpPcm read, void* ctx, bool double_rate, volatile bool* stop) {
    if(memmgr_heap_get_max_free_block() < RING + 1024) return false;
    if(!furi_hal_speaker_acquire(1000)) return false;
    Player p = {.ring = malloc(RING)};
    refill(&p, read, ctx);

    /* Volume must be > 0: with 0 the HAL stops the speaker instead of starting it. This sets up
     * TIM16 for PWM on the speaker pin; everything below then overrides its timing. */
    furi_hal_speaker_start(1000.0f, 1.0f);
    LL_TIM_DisableCounter(TIM16);
    LL_TIM_SetPrescaler(TIM16, 0);
    LL_TIM_SetAutoReload(TIM16, PWM_ARR);
    LL_TIM_SetRepetitionCounter(
        TIM16, double_rate ? 0 : 1); /* a sample every carrier period, or every second one */
    LL_TIM_OC_SetMode(TIM16, LL_TIM_CHANNEL_CH1, LL_TIM_OCMODE_PWM1);
    LL_TIM_OC_SetCompareCH1(TIM16, 0); /* start from idle; callers ramp up */
    LL_TIM_CC_EnableChannel(TIM16, LL_TIM_CHANNEL_CH1);
    LL_TIM_EnableAllOutputs(TIM16);
    LL_TIM_GenerateEvent_UPDATE(TIM16);
    LL_TIM_ClearFlag_UPDATE(TIM16);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1UpTim16, player_isr, &p);
    LL_TIM_EnableIT_UPDATE(TIM16);
    LL_TIM_EnableCounter(TIM16);

    const uint32_t t0 = furi_get_tick();
    uint32_t low = RING; /* the least there was in the ring before a refill */
    while(!(p.end && p.r == p.w) && !(stop && *stop)) {
        if(!p.end) low = MIN(low, p.w - p.r);
        refill(&p, read, ctx);
        furi_delay_ms(5);
        if(p.r == 0 && furi_get_tick() - t0 > 500) break; /* timer interrupt not running */
    }

    LL_TIM_DisableIT_UPDATE(TIM16);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1UpTim16, NULL, NULL);
    furi_hal_speaker_stop();
    furi_hal_speaker_release();
    free(p.ring);
    FURI_LOG_I(
        "CommTechPlay",
        "%lu samples in %lu ms, late %lu, lowest %lu",
        p.r,
        furi_get_tick() - t0,
        p.late,
        low);
    return true;
}
