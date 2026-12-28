/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/*
 * Pretends to be a chip. The ST25R3916 is a passive target in transparent mode, set up by the
 * firmware's own ISO 15693 listener. Each falling edge of its gap detector (MISO), i.e. each pulse
 * of the reader, triggers two DMA channels, without the CPU:
 *   ch1 the next level -> GPIOB->BSRR (PB5 = MOSI = load modulation), from a ring that its
 *       half/full interrupts refill
 *   ch2 clears the EXTI pending flag, or no further edge gets through
 */
#include "cp_answer.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_bus.h>
#include <furi_hal_nfc.h>
#include <furi_hal_resources.h>
#include <furi_hal_spi.h>
#include <st25r3916.h>
#include <st25r3916_reg.h>
#include <stm32wbxx_ll_dma.h>
#include <stm32wbxx_ll_dmamux.h>
#include <stm32wbxx_ll_tim.h>

#define PIN_MOSI  (1U << 5) /* PB5 */
#define US        64U /* TIM2 ticks */
#define RX_CONF   0x19 /* the gap detector setting that heard the original reader best */
#define RING      1024 /* slots; half a ring is 5 ms */

/* Load strengths: driver resistance while modulated (register 0x29), driver and/or external load */
static const struct {
    uint8_t ptm_res;
    uint8_t aux;
} strength[CP_ANSWER_VARIANTS / 2] = {
    {0, ST25R3916_REG_AUX_MOD_lm_dri | ST25R3916_REG_AUX_MOD_lm_ext},
    {0, ST25R3916_REG_AUX_MOD_lm_dri},
    {0, ST25R3916_REG_AUX_MOD_lm_ext},
    {3, ST25R3916_REG_AUX_MOD_lm_dri},
    {6, ST25R3916_REG_AUX_MOD_lm_dri},
    {9, ST25R3916_REG_AUX_MOD_lm_dri},
};

typedef struct {
    CpAnswerChip chip;
    uint32_t variant;
    uint32_t next; /* slot of the next word to go into the ring */
    volatile uint32_t rounds; /* times the DMA went through the whole ring */
    uint32_t clear_mask; /* the DMA reads it */
    uint32_t ring[RING];
} Answer;

static Answer* an;

/* The burst's level in a slot, as cp_capture_id reads it: the ID with 1010... before and 0101...
 * after it. */
static bool burst_level(uint32_t slot) {
    if(slot < CP_ID_SLOT) return !(slot & 1);
    slot -= CP_ID_SLOT;
    if(slot >= CP_ID_BITS) return (slot - CP_ID_BITS) & 1;
    return an->chip.id[slot >> 3] >> (7 - (slot & 7)) & 1;
}

/* True if the load is on in a slot. The reader sees each bit one slot later than cp_capture_id
 * reads it (as in read_once): shift 1 sends it in the reader's slot, shift 0 one earlier. */
static bool load_on(uint32_t slot) {
    const uint32_t shift = an->variant & 1;
    if(slot < CP_ID_BURST) return !burst_level(slot >= shift ? slot - shift : 1);
    const uint32_t bit = slot - CP_ID_BURST + 1 - shift;
    return bit < an->chip.nbits && (an->chip.bits[bit >> 3] >> (bit & 7) & 1);
}

static void fill(uint32_t from, uint32_t n) {
    for(uint32_t i = from; i < from + n; i++)
        an->ring[i] = load_on(an->next++) ? PIN_MOSI : PIN_MOSI << 16;
}

static void ring_isr(void* ctx) {
    UNUSED(ctx);
    if(LL_DMA_IsActiveFlag_HT1(DMA1)) {
        LL_DMA_ClearFlag_HT1(DMA1);
        fill(0, RING / 2);
    }
    if(LL_DMA_IsActiveFlag_TC1(DMA1)) {
        LL_DMA_ClearFlag_TC1(DMA1);
        an->rounds++;
        fill(RING / 2, RING / 2);
    }
}

static void channel(uint32_t ch, uint32_t cfg, volatile uint32_t* reg, uint32_t* mem, uint32_t n) {
    LL_DMA_DisableChannel(DMA1, ch);
    LL_DMA_ConfigTransfer(DMA1, ch, cfg | LL_DMA_PDATAALIGN_WORD | LL_DMA_MDATAALIGN_WORD);
    LL_DMA_SetPeriphAddress(DMA1, ch, (uint32_t)reg);
    LL_DMA_SetMemoryAddress(DMA1, ch, (uint32_t)mem);
    LL_DMA_SetDataLength(DMA1, ch, n);
    LL_DMA_SetPeriphRequest(DMA1, ch, LL_DMAMUX_REQ_GENERATOR0);
    LL_DMA_EnableChannel(DMA1, ch);
}

static void disarm(void) {
    LL_DMAMUX_DisableRequestGen(DMAMUX1, LL_DMAMUX_REQ_GEN_0);
    LL_DMA_DeInit(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_DeInit(DMA1, LL_DMA_CHANNEL_2);
    furi_hal_gpio_write(&gpio_spi_r_mosi, false);
}

/* Ready for the first pulse on an EXTI line. The ring must hold the first slots. */
static void arm(uint32_t line, uint32_t exti_line) {
    disarm();
    an->rounds = 0;
    channel(
        LL_DMA_CHANNEL_1,
        LL_DMA_DIRECTION_MEMORY_TO_PERIPH | LL_DMA_MODE_CIRCULAR | LL_DMA_MEMORY_INCREMENT |
            LL_DMA_PRIORITY_VERYHIGH,
        &GPIOB->BSRR,
        an->ring,
        RING);
    LL_DMA_ClearFlag_GI1(DMA1);
    LL_DMA_EnableIT_HT(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_EnableIT_TC(DMA1, LL_DMA_CHANNEL_1);
    an->clear_mask = 1U << line;
    channel(
        LL_DMA_CHANNEL_2,
        LL_DMA_DIRECTION_MEMORY_TO_PERIPH | LL_DMA_MODE_CIRCULAR | LL_DMA_PRIORITY_MEDIUM,
        &EXTI->PR1,
        &an->clear_mask,
        1);
    LL_DMAMUX_SetRequestSignalID(DMAMUX1, LL_DMAMUX_REQ_GEN_0, exti_line);
    LL_DMAMUX_SetRequestGenPolarity(DMAMUX1, LL_DMAMUX_REQ_GEN_0, LL_DMAMUX_REQ_GEN_POL_RISING);
    LL_DMAMUX_SetGenRequestNb(DMAMUX1, LL_DMAMUX_REQ_GEN_0, 1);
    LL_DMAMUX_EnableRequestGen(DMAMUX1, LL_DMAMUX_REQ_GEN_0);
    EXTI->PR1 = an->clear_mask;
}

/* Pulses so far. Can be a ring too low for a moment as the DMA wraps round. */
static uint32_t seen(void) {
    return an->rounds * RING + RING - LL_DMA_GetDataLength(DMA1, LL_DMA_CHANNEL_1);
}

static void clock_start(void) {
    LL_TIM_SetPrescaler(TIM2, 0);
    LL_TIM_SetCounterMode(TIM2, LL_TIM_COUNTERMODE_UP);
    LL_TIM_SetAutoReload(TIM2, 0xFFFFFFFFUL);
    LL_TIM_GenerateEvent_UPDATE(TIM2);
    LL_TIM_SetCounter(TIM2, 0);
    LL_TIM_EnableCounter(TIM2);
}

static void prepare(const CpAnswerChip* c, uint32_t variant) {
    an->chip = *c;
    an->variant = variant;
    an->next = 0;
    fill(0, RING);
}

const char* cp_answer_open(void) {
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) return "NFC is busy";
    furi_hal_nfc_low_power_mode_stop();
    /* ends with the chip in transparent mode and the SPI pins released */
    furi_hal_nfc_set_mode(FuriHalNfcModeListener, FuriHalNfcTechIso15693);
    an = malloc(sizeof(Answer));
    memset(an, 0, sizeof(Answer));
    furi_hal_bus_enable(FuriHalBusTIM2);
    furi_hal_interrupt_set_isr_ex(
        FuriHalInterruptIdDma1Ch1, FuriHalInterruptPriorityHighest, ring_isr, NULL);
    return NULL;
}

void cp_answer_close(void) {
    furi_hal_interrupt_set_isr(FuriHalInterruptIdDma1Ch1, NULL, NULL);
    furi_hal_bus_disable(FuriHalBusTIM2);
    furi_hal_nfc_reset_mode(); /* leaves transparent mode, restores the pins */
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();
    free(an);
    an = NULL;
}

void cp_answer_poll(const CpAnswerChip* c, uint32_t variant, uint32_t timeout_ms, CpAnswer* a) {
    const FuriHalSpiBusHandle* h = &furi_hal_spi_bus_handle_nfc;
    const uint32_t s = variant / 2;
    a->strays = 0;
    prepare(c, variant);

    /* back to SPI; the load resistances only take effect if set before target mode starts */
    furi_hal_spi_bus_handle_init(h);
    st25r3916_direct_cmd(h, ST25R3916_CMD_UNMASK_RECEIVE_DATA);
    st25r3916_change_reg_bits(h, ST25R3916_REG_MODE, ST25R3916_REG_MODE_targ, 0);
    st25r3916_write_reg(h, ST25R3916_REG_P2P_RX_CONF, RX_CONF);
    st25r3916_write_reg(h, ST25R3916_REG_PT_MOD, strength[s].ptm_res << 4 | 0x0F);
    st25r3916_change_reg_bits(
        h,
        ST25R3916_REG_AUX_MOD,
        ST25R3916_REG_AUX_MOD_lm_dri | ST25R3916_REG_AUX_MOD_lm_ext,
        strength[s].aux);
    st25r3916_change_reg_bits(
        h, ST25R3916_REG_MODE, ST25R3916_REG_MODE_targ, ST25R3916_REG_MODE_targ_targ);
    st25r3916_direct_cmd(h, ST25R3916_CMD_TRANSPARENT_MODE);
    furi_hal_spi_bus_handle_deinit(h);
    furi_hal_gpio_write(&gpio_spi_r_mosi, false);

    furi_hal_gpio_init(&gpio_spi_r_miso, GpioModeInterruptFall, GpioPullNo, GpioSpeedVeryHigh);
    const bool irq = NVIC_GetEnableIRQ(EXTI4_IRQn);
    NVIC_DisableIRQ(EXTI4_IRQn);
    const uint32_t imr = EXTI->IMR1;
    EXTI->IMR1 = imr | 1U << 4;
    clock_start();
    arm(4, LL_DMAMUX_REQ_GEN_EXTI_LINE4);

    /* The burst has 188 pulses about 0.6 ms after the field comes on; the main read, if the reader
     * accepts the answer, starts 3.3 ms after it. */
    uint32_t n = 0, last = 0;
    while(true) {
        const uint32_t now = TIM2->CNT;
        const uint32_t m = seen();
        if(m > n) { /* not !=: see seen() */
            n = m;
            last = now;
        } else if(n >= 20) {
            if(now - last > 8000U * US) break;
        } else if(n && now - last > 100U * US) {
            /* stray edges as the field comes on: start again, so that slot 0 is the first pulse */
            arm(4, LL_DMAMUX_REQ_GEN_EXTI_LINE4);
            n = 0;
            a->strays++;
        }
        if(n < 20 && now > timeout_ms * 1000U * US) break;
        /* The DMA answers by itself, so sleep: other threads (the Back button!) need the CPU. Only
         * stray edges need a quick reaction. */
        if(n == 0 || n >= 20) furi_delay_ms(1);
    }
    a->dips = n;

    disarm();
    LL_TIM_DisableCounter(TIM2);
    furi_hal_gpio_init(&gpio_spi_r_miso, GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);
    EXTI->IMR1 = imr;
    EXTI->PR1 = 1U << 4;
    NVIC_ClearPendingIRQ(EXTI4_IRQn);
    if(irq) NVIC_EnableIRQ(EXTI4_IRQn);
}

#ifdef CP_ANSWER_TEST
uint32_t cp_answer_self_test(const CpAnswerChip* c, uint32_t variant) {
    prepare(c, variant);
    furi_hal_gpio_write(&gpio_ext_pa7, true);
    furi_hal_gpio_init(&gpio_ext_pa7, GpioModeInterruptFall, GpioPullNo, GpioSpeedVeryHigh);
    /* keep the EXTI routing, but drive the pin */
    LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_7, LL_GPIO_MODE_OUTPUT);
    const uint32_t imr = EXTI->IMR1;
    EXTI->IMR1 = imr | 1U << 7;
    clock_start();
    arm(7, LL_DMAMUX_REQ_GEN_EXTI_LINE7);
    uint32_t good = 0;
    /* interrupts stay on, for the ring; one that delays a pulse does no harm */
    for(uint32_t k = 0; k < CP_ANSWER_SLOTS; k++) {
        const bool want = load_on(k);
        const uint32_t t = TIM2->CNT;
        furi_hal_gpio_write(&gpio_ext_pa7, false);
        while(TIM2->CNT - t < 1U * US) {
        }
        const bool early = furi_hal_gpio_read(&gpio_spi_r_mosi);
        while(TIM2->CNT - t < 79U) {
        }
        furi_hal_gpio_write(&gpio_ext_pa7, true);
        while(TIM2->CNT - t < 8U * US) {
        }
        if(early == want && furi_hal_gpio_read(&gpio_spi_r_mosi) == want) good++;
        while(TIM2->CNT - t < 636U) {
        }
    }
    if(seen() != CP_ANSWER_SLOTS) good = 0;
    disarm();
    LL_TIM_DisableCounter(TIM2);
    furi_hal_gpio_init(&gpio_ext_pa7, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    EXTI->IMR1 = imr;
    EXTI->PR1 = 1U << 7;
    return good;
}
#endif
