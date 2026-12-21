/* S7: Geiger counter board on A7. SPDX-License-Identifier: MIT
 *
 * TIM17 free-runs at 64 MHz with no prescaler. Its channel 1 is wired to
 * PA7 (alternate function 14) and latches the counter on the falling edge
 * of the board's pulse, so the timestamp does not include the interrupt
 * entry delay. The update interrupt counts 16-bit overflows (one every
 * 1.024 ms) and the capture is extended to 64 bits in the same handler;
 * geiger_extend() resolves a capture that races an overflow.
 *
 * Why TIM17: TIM2, the only 32-bit timer, belongs to Sub-GHz async RX and
 * the IR receiver; TIM16 drives the speaker (we need it for clicks); TIM1
 * is PWM on PA7 and IR transmit. In the firmware only NFC uses TIM17, and
 * only while the NFC chip is out of low-power mode, which no running app
 * but NFC does. If TIM17 is on anyway, S7 reports "busy" and stays off
 * rather than take it (furi_hal_bus_enable crashes on an enabled timer).
 *
 * TIM17 capture does not use EXTI, so line 7 (shared by PA7 and PB7, the
 * expansion module detector) is not involved and the expansion service
 * can stay on.
 *
 * While listening the app holds 5 V on the header (turning it on only if
 * it was off, and off again only if it turned it on) and insomnia: TIM17
 * stops in STOP mode.
 */
#include "hw.h"

#include <furi_hal_gpio.h>
#include <furi_hal_interrupt.h>
#include <furi_hal_power.h>
#include <furi_hal_resources.h>

#define GEIGER_PIN   (&gpio_ext_pa7)
#define GEIGER_IRQ   FuriHalInterruptIdTim1TrgComTim17
#define GEIGER_ICF   3u /* input filter: 8 samples at 64 MHz, rejects < 125 ns spikes */
#define OTG_ATTEMPTS 5u

static void geiger_isr(void* context) {
    SourcesHw* hw = context;
    const uint32_t sr = TIM17->SR;
    if(sr & TIM_SR_CC1IF) {
        const uint16_t capture = (uint16_t)TIM17->CCR1; /* reading clears CC1IF */
        const uint64_t ts = geiger_extend(hw->geiger_overflows, capture, (sr & TIM_SR_UIF) != 0u);
        if(sr & TIM_SR_CC1OF) {
            TIM17->SR = ~TIM_SR_CC1OF; /* a pulse was overwritten before we read it */
            hw->geiger_drops++;
        }
        if(furi_stream_buffer_send(hw->geiger_buf, &ts, sizeof(ts), 0) != sizeof(ts)) {
            hw->geiger_drops++;
        }
    }
    if(sr & TIM_SR_UIF) {
        TIM17->SR = ~TIM_SR_UIF;
        hw->geiger_overflows++;
    }
}

static void otg_on(SourcesHw* hw) {
    hw->otg_by_us = false;
    if(furi_hal_power_is_otg_enabled()) return;
    for(uint32_t i = 0; i < OTG_ATTEMPTS && !furi_hal_power_is_otg_enabled(); i++) {
        furi_hal_power_enable_otg();
        furi_delay_ms(10);
    }
    hw->otg_by_us = furi_hal_power_is_otg_enabled();
}

void geiger_hw_start(SourcesHw* hw, uint32_t now_ms) {
    if(hw->geiger_on) return;
    if(furi_hal_bus_is_enabled(FuriHalBusTIM17)) {
        geiger_set_busy(&hw->geiger, now_ms);
        return;
    }
    otg_on(hw);
    furi_hal_power_insomnia_enter();

    furi_stream_buffer_reset(hw->geiger_buf);
    hw->geiger_overflows = 0;
    geiger_forget_last(&hw->geiger);

    furi_hal_bus_enable(FuriHalBusTIM17);
    RCC->APB2SMENR |= RCC_APB2SMENR_TIM17SMEN; /* keep counting in sleep */
    furi_hal_gpio_init_ex(
        GEIGER_PIN, GpioModeAltFunctionPushPull, GpioPullUp, GpioSpeedVeryHigh, GpioAltFn14TIM17);

    TIM17->CR1 = 0;
    TIM17->PSC = 0;
    TIM17->ARR = 0xFFFFu;
    TIM17->CCER = 0;
    /* CC1 as input from TI1, no prescaler, filter */
    TIM17->CCMR1 = TIM_CCMR1_CC1S_0 | (GEIGER_ICF << TIM_CCMR1_IC1F_Pos);
    /* Falling edge: CC1P = 1, CC1NP = 0 */
    TIM17->CCER = TIM_CCER_CC1P | TIM_CCER_CC1E;
    TIM17->EGR = TIM_EGR_UG; /* load PSC and ARR */
    TIM17->SR = 0;
    TIM17->DIER = TIM_DIER_CC1IE | TIM_DIER_UIE;
    furi_hal_interrupt_set_isr(GEIGER_IRQ, geiger_isr, hw);
    TIM17->CR1 = TIM_CR1_CEN;

    hw->geiger_on = true;
}

void geiger_hw_stop(SourcesHw* hw) {
    if(!hw->geiger_on) return;
    TIM17->DIER = 0;
    TIM17->CR1 = 0;
    furi_hal_interrupt_set_isr(GEIGER_IRQ, NULL, NULL);
    TIM17->SR = 0;
    furi_hal_bus_disable(FuriHalBusTIM17);
    furi_hal_gpio_init_simple(GEIGER_PIN, GpioModeAnalog);
    if(hw->otg_by_us) furi_hal_power_disable_otg();
    hw->otg_by_us = false;
    furi_hal_power_insomnia_exit();
    geiger_forget_last(&hw->geiger);
    hw->geiger_on = false;
}

/* Hardware and source state follow the detection state. */
static void sync(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    const bool want = geiger_listening(&hw->geiger);
    if(want && !hw->geiger_on) geiger_hw_start(hw, now_ms);
    if(!geiger_listening(&hw->geiger) && hw->geiger_on) geiger_hw_stop(hw);
    sources_set_active(s, pool, SrcGeiger, geiger_source_active(&hw->geiger), now_ms);
}

void geiger_hw_config(Sources* s, SourcesHw* hw, Pool* pool, GeigerMode mode, uint32_t now_ms) {
    geiger_hw_stop(hw);
    geiger_init(&hw->geiger, mode, now_ms);
    sync(s, hw, pool, now_ms);
}

void geiger_hw_retry(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    geiger_retry(&hw->geiger, now_ms);
    sync(s, hw, pool, now_ms);
}

uint32_t geiger_hw_poll(Sources* s, SourcesHw* hw, Pool* pool, uint32_t now_ms) {
    GeigerDetect* g = &hw->geiger;
    uint32_t accepted = 0;
    if(hw->geiger_on) {
        uint64_t ts[32];
        uint32_t left = HW_DRAIN_MAX_SAMPLES;
        while(left) {
            const size_t want = (left < 32u ? left : 32u) * sizeof(uint64_t);
            const size_t got =
                furi_stream_buffer_receive(hw->geiger_buf, ts, want, 0) / sizeof(uint64_t);
            for(size_t i = 0; i < got; i++) {
                uint64_t interval = 0;
                const GeigerPulse r = geiger_pulse(g, ts[i], now_ms, &interval);
                if(r == GeigerPulseGlitch) continue;
                accepted++;
                sources_set_active(s, pool, SrcGeiger, geiger_source_active(g), now_ms);
                if(r == GeigerPulseInterval) {
                    source_feed(
                        s,
                        pool,
                        SrcGeiger,
                        (uint32_t)interval,
                        &interval,
                        sizeof(interval),
                        now_ms);
                }
                interval = 0;
            }
            left -= (uint32_t)got;
            if(got * sizeof(uint64_t) < want) break;
        }
        ue_memzero(ts, sizeof(ts));
    }
    geiger_poll(g, now_ms);
    sync(s, hw, pool, now_ms);
    s->drops[SrcGeiger] = hw->geiger_drops;
    return accepted;
}
