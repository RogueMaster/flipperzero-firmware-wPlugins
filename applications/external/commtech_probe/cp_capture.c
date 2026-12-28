/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/*
 * Reads a CommTech chip: drives the ST25R3916 in transparent mode as a CommTech reader.
 *
 * 1. Wake: TIM2 update events trigger three DMA1 channels that play the reader's wake sequence:
 *      ch1 -> GPIOB->BSRR  (PB5 = MOSI = modulation input of the ST25R3916)
 *      ch2 -> TIM2->ARR    (length of the next level, ARR preload off)
 *      ch3 -> GPIOA->BSRR  (PA7 = header pin 2, a copy of the modulation for a scope; low = dip)
 *    A ring is refilled from the DMA1 ch2 half/full interrupts by a generator that reproduces the
 *    measured reader timing exactly (no drift: absolute time in ps).
 * 2. Read: the CPU then clocks the chip slowly, one dip per slot, and measures the field's
 *    amplitude in each slot with the ST25R3916's own A/D converter.
 */
#include "cp_capture.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_nfc.h>
#include <furi_hal_resources.h>
#include <furi_hal_cortex.h>
#include <st25r3916.h>
#include <st25r3916_reg.h>
#include <stm32wbxx_ll_dma.h>
#include <stm32wbxx_ll_dmamux.h>
#include <stm32wbxx_ll_tim.h>

#define TAG "CommTechCap"

/* Reader timing (ps), measured on an original reader with an oscilloscope */
#define WAKE_DIP_PS    53080000ULL /* first carrier gap */
#define WAKE_GAP_PS    693480000ULL /* carrier before the first burst */
#define SLOT_PS        9959600ULL /* 100.406 kHz */
#define BURST_GAP_PS   23240000ULL /* the one long slot inside the wake burst */
#define PAUSE_PS       3308520000ULL /* last burst dip to first main dip */
#define BURST_A        44
#define BURST_B        144
#define SYNC_SLOT_MOD  87 /* slot index (mod 256) of the long slot, as on the real reader */
#define TICKS_PER_PS_N 64ULL
#define TICKS_PER_PS_D 1000000ULL /* 64 MHz: ticks = ps * 64 / 1e6 */

#define RING     256
#define PIN_MOSI (1U << 5) /* PB5 */
#define PIN_PA7  (1U << 7)

#define DIP_NS 1240 /* width of each carrier dip, as on the real reader */
#define PERIOD_US \
    50 /* slot length: the chip replies at 15-50 us per bit; 50 leaves time to measure */
#define MEAS_US    25 /* conversion wait after MEASURE_AMPLITUDE */
#define MEAS_AT_US 2 /* earliest start of the measurement, after the dip starts */

typedef struct {
    /* generator state */
    uint8_t phase;
    uint8_t sub;
    uint32_t i;
    uint64_t t_q16;
    uint64_t k_ticks;
    uint64_t q_dip, q_slot_off, q_idle;
    bool finished;
    uint32_t halves_after_finish;
    volatile bool done;
    volatile uint32_t underruns;

    /* rings */
    uint32_t bsrr_b[RING];
    uint32_t bsrr_a[RING];
    uint32_t arr[RING];
} CpState;

static CpState* st = NULL;

/* ---------------- wake sequence generator ---------------- */

/* Time is kept in Q16 timer ticks (1/65536 of a 64 MHz tick), so the interrupt only adds.
 * Durations used in the main train are converted once, in cp_capture_run. */
static uint64_t ps_to_q16(uint64_t ps) {
    return ps * TICKS_PER_PS_N * 65536ULL / TICKS_PER_PS_D;
}

static void emit(uint32_t pos, bool dip, uint64_t dur_q16) {
    st->t_q16 += dur_q16;
    uint64_t k = st->t_q16 >> 16;
    uint32_t ticks = (uint32_t)(k - st->k_ticks);
    st->k_ticks = k;
    if(ticks < 8) ticks = 8;

    /* MOSI high = modulation (carrier dip) */
    st->bsrr_b[pos] = dip ? PIN_MOSI : (PIN_MOSI << 16);
    st->bsrr_a[pos] = dip ? (PIN_PA7 << 16) : PIN_PA7;
    st->arr[pos] = ticks - 1;
}

static void gen_next(uint32_t pos) {
    const uint64_t dip = DIP_NS * 1000ULL;
    switch(st->phase) {
    case 0:
        emit(pos, true, ps_to_q16(WAKE_DIP_PS));
        st->phase = 1;
        break;
    case 1:
        emit(pos, false, ps_to_q16(WAKE_GAP_PS));
        st->phase = 2;
        st->i = 0;
        st->sub = 0;
        break;
    case 2: /* burst A */
        if(st->sub == 0) {
            emit(pos, true, st->q_dip);
            st->sub = 1;
        } else {
            emit(
                pos, false, st->i == BURST_A - 1 ? ps_to_q16(BURST_GAP_PS - dip) : st->q_slot_off);
            st->sub = 0;
            if(++st->i == BURST_A) {
                st->phase = 3;
                st->i = 0;
            }
        }
        break;
    case 3: /* burst B, then the pause */
        if(st->sub == 0) {
            emit(pos, true, st->q_dip);
            st->sub = 1;
        } else if(st->i < BURST_B - 1) {
            emit(pos, false, st->q_slot_off);
            st->sub = 0;
            st->i++;
        } else {
            emit(pos, false, ps_to_q16(PAUSE_PS - dip));
            st->phase = 4;
        }
        break;
    default: /* tail: the CPU takes over after the pause */
        emit(pos, false, st->q_idle);
        st->finished = true;
        break;
    }
}

static void fill(uint32_t from, uint32_t count) {
    for(uint32_t n = 0; n < count; n++)
        gen_next(from + n);
}

static void tx_dma_isr(void* context) {
    UNUSED(context);
    bool ht = LL_DMA_IsActiveFlag_HT2(DMA1);
    bool tc = LL_DMA_IsActiveFlag_TC2(DMA1);
    if(ht && tc) st->underruns++;
    if(ht) {
        LL_DMA_ClearFlag_HT2(DMA1);
        fill(0, RING / 2);
    }
    if(tc) {
        LL_DMA_ClearFlag_TC2(DMA1);
        fill(RING / 2, RING / 2);
    }
    if(st->finished && (ht || tc)) {
        if(++st->halves_after_finish >= 3) st->done = true;
    }
}

/* ---------------- DMA helpers ---------------- */

static void dma_cfg(
    DMA_TypeDef* dma,
    uint32_t ch,
    uint32_t dir_mode,
    uint32_t periph,
    uint32_t mem,
    uint32_t len,
    uint32_t req) {
    LL_DMA_DisableChannel(dma, ch);
    LL_DMA_ConfigTransfer(dma, ch, dir_mode);
    LL_DMA_SetPeriphAddress(dma, ch, periph);
    LL_DMA_SetMemoryAddress(dma, ch, mem);
    LL_DMA_SetDataLength(dma, ch, len);
    LL_DMA_SetPeriphRequest(dma, ch, req);
}

#define TX_WORD_CIRC                                                                        \
    (LL_DMA_DIRECTION_MEMORY_TO_PERIPH | LL_DMA_MODE_CIRCULAR | LL_DMA_PERIPH_NOINCREMENT | \
     LL_DMA_MEMORY_INCREMENT | LL_DMA_PDATAALIGN_WORD | LL_DMA_MDATAALIGN_WORD)
/* ---------------- slot loop ---------------- */

static inline void wait_until(uint32_t t) {
    while((int32_t)(DWT->CYCCNT - t) < 0) {
    }
}

/* Pin state of the GPIO ports the NFC SPI uses, so the SPI <-> transparent pin switch can be
 * replayed with a few register writes instead of furi_hal_spi_bus_handle_init/deinit (~35 us
 * each). Only bits that differ between the two states are touched. */
typedef struct {
    GPIO_TypeDef* port;
    uint32_t moder[2], otyper[2], pupdr[2], afr0[2], afr1[2];
    uint32_t m_moder, m_otyper, m_pupdr, m_afr0, m_afr1;
} PortSnap;
static void snap_take(PortSnap* p, int which) {
    p->moder[which] = p->port->MODER;
    p->otyper[which] = p->port->OTYPER;
    p->pupdr[which] = p->port->PUPDR;
    p->afr0[which] = p->port->AFR[0];
    p->afr1[which] = p->port->AFR[1];
}
static void snap_masks(PortSnap* p) {
    p->m_moder = p->moder[0] ^ p->moder[1];
    p->m_otyper = p->otyper[0] ^ p->otyper[1];
    p->m_pupdr = p->pupdr[0] ^ p->pupdr[1];
    p->m_afr0 = p->afr0[0] ^ p->afr0[1];
    p->m_afr1 = p->afr1[0] ^ p->afr1[1];
}
static inline void snap_apply(const PortSnap* p, int which) {
    /* AFR first, so a pin entering alternate-function mode already has the right function */
    p->port->AFR[0] = (p->port->AFR[0] & ~p->m_afr0) | (p->afr0[which] & p->m_afr0);
    p->port->AFR[1] = (p->port->AFR[1] & ~p->m_afr1) | (p->afr1[which] & p->m_afr1);
    p->port->OTYPER = (p->port->OTYPER & ~p->m_otyper) | (p->otyper[which] & p->m_otyper);
    p->port->PUPDR = (p->port->PUPDR & ~p->m_pupdr) | (p->pupdr[which] & p->m_pupdr);
    p->port->MODER = (p->port->MODER & ~p->m_moder) | (p->moder[which] & p->m_moder);
}

/* Raw SPI to the ST25R3916 while the bus is held for the whole fast loop. The st25r3916_* calls
 * acquire and reconfigure the bus on every call (~6 us each); a 1-byte transfer itself takes ~1 us. */
static inline uint8_t raw_x(SPI_TypeDef* spi, uint8_t b) {
    while(!(spi->SR & SPI_SR_TXE)) {
    }
    *(volatile uint8_t*)&spi->DR = b;
    while(!(spi->SR & SPI_SR_RXNE)) {
    }
    return *(volatile uint8_t*)&spi->DR;
}
static inline void raw_end(SPI_TypeDef* spi) {
    while(spi->SR & SPI_SR_BSY) {
    }
}
static inline void raw_cmd(const FuriHalSpiBusHandle* h, uint8_t cmd) {
    furi_hal_gpio_write(h->cs, false);
    raw_x(h->bus->spi, cmd);
    raw_end(h->bus->spi);
    furi_hal_gpio_write(h->cs, true);
}
static inline uint8_t raw_read(const FuriHalSpiBusHandle* h, uint8_t reg) {
    furi_hal_gpio_write(h->cs, false);
    raw_x(h->bus->spi, 0x40 | reg);
    uint8_t v = raw_x(h->bus->spi, 0);
    raw_end(h->bus->spi);
    furi_hal_gpio_write(h->cs, true);
    return v;
}

/* The chip holds each bit as a field level for the whole slot, so one dip and one amplitude
 * measurement per slot is enough. Nothing else runs in the loop so the slot can be short.
 * Slot k is 2.5 times as long when (k & long_mask) == long_slot. */
static PortSnap snaps[3];

static bool read_slots(
    const FuriHalSpiBusHandle* h,
    CpResult* r,
    uint32_t n,
    uint32_t long_mask,
    uint32_t long_slot) {
    uint8_t* amp = r->amp + r->count;
    const uint32_t cpu = SystemCoreClock / 1000000U;
    const uint32_t period = PERIOD_US * cpu;
    const uint32_t dip = DIP_NS * cpu / 1000U;
    const uint32_t meas_at = MEAS_AT_US * cpu;
    const uint32_t start_tick = furi_get_tick();
    const uint32_t limit_ms = n * PERIOD_US / 1000U * 4U + 2000U;

    uint32_t t_next = DWT->CYCCNT + 5 * cpu;
    for(uint32_t k = 0; k < n; k++) {
        if((k & 63) == 0 && furi_get_tick() - start_tick > limit_ms) {
            r->error = "Read time limit";
            r->count += k;
            return false;
        }
        /* target too far ahead (counter wrapped): resync */
        if((int32_t)(t_next - DWT->CYCCNT) > (int32_t)(period * 3U)) t_next = DWT->CYCCNT;
        wait_until(t_next);

        raw_cmd(h, ST25R3916_CMD_TRANSPARENT_MODE);
        /* atomic: other threads (the display, SD card) reconfigure pins on the same ports */
        {
            FURI_CRITICAL_ENTER();
            for(int i = 0; i < 3; i++)
                snap_apply(&snaps[i], 1);
            FURI_CRITICAL_EXIT();
        }
        FURI_CRITICAL_ENTER();
        const uint32_t a = DWT->CYCCNT;
        furi_hal_gpio_write(&gpio_spi_r_mosi, true);
        furi_hal_gpio_write(&gpio_ext_pa7, false);
        while(DWT->CYCCNT - a < dip) {
        }
        furi_hal_gpio_write(&gpio_spi_r_mosi, false);
        furi_hal_gpio_write(&gpio_ext_pa7, true);
        FURI_CRITICAL_EXIT();
        {
            FURI_CRITICAL_ENTER();
            for(int i = 0; i < 3; i++)
                snap_apply(&snaps[i], 0);
            FURI_CRITICAL_EXIT();
        }

        wait_until(a + meas_at);
        raw_cmd(h, ST25R3916_CMD_MEASURE_AMPLITUDE);
        furi_hal_cortex_delay_us(MEAS_US);
        amp[k] = raw_read(h, ST25R3916_REG_AD_RESULT);

        t_next += ((k & long_mask) == long_slot) ? (period * 5U / 2U) : period;
    }
    r->count += n;
    return true;
}

/* Gets ready for read_slots. */
static bool slots_prepare(const FuriHalSpiBusHandle* h, CpResult* r) {
    /* learn the two pin states once: 0 = SPI (now), 1 = after deinit (transparent) */
    snaps[0].port = GPIOA;
    snaps[1].port = GPIOB;
    snaps[2].port = GPIOE;
    for(int i = 0; i < 3; i++)
        snap_take(&snaps[i], 0);
    furi_hal_spi_bus_handle_deinit(h);
    for(int i = 0; i < 3; i++)
        snap_take(&snaps[i], 1);
    furi_hal_spi_bus_handle_init(h);
    for(int i = 0; i < 3; i++)
        snap_masks(&snaps[i]);

    /* the NFC HAL already holds the SPI bus for the whole read (furi_hal_nfc_acquire), so this
     * just drives SPI1 and chip select, as the st25r3916 driver does. Check that it works. */
    uint8_t drv = 0, mode = 0;
    st25r3916_read_reg(h, ST25R3916_REG_TX_DRIVER, &drv);
    const uint8_t drv_raw = raw_read(h, ST25R3916_REG_TX_DRIVER);
    const uint8_t mode_raw = raw_read(h, ST25R3916_REG_MODE);
    st25r3916_read_reg(h, ST25R3916_REG_MODE, &mode);
    if(drv_raw != drv || mode_raw != mode) {
        r->error = "Raw SPI check failed";
        return false;
    }
    return true;
}

/* The chip's ID: the wake gap, then the wake burst clocked slowly like the main read, the pause, and
 * the start of the main read to check that the chip carries on as usual. */
static void id_loop(const FuriHalSpiBusHandle* h, CpResult* r) {
    const uint32_t cpu = SystemCoreClock / 1000000U;
    raw_cmd(h, ST25R3916_CMD_TRANSPARENT_MODE);
    FURI_CRITICAL_ENTER();
    for(int i = 0; i < 3; i++)
        snap_apply(&snaps[i], 1);
    const uint32_t a = DWT->CYCCNT;
    furi_hal_gpio_write(&gpio_spi_r_mosi, true);
    wait_until(a + (uint32_t)(WAKE_DIP_PS / 1000000ULL) * cpu);
    furi_hal_gpio_write(&gpio_spi_r_mosi, false);
    const uint32_t b = DWT->CYCCNT;
    for(int i = 0; i < 3; i++)
        snap_apply(&snaps[i], 0);
    FURI_CRITICAL_EXIT();
    wait_until(b + (uint32_t)(WAKE_GAP_PS / 1000000ULL) * cpu);
    if(!read_slots(h, r, CP_ID_BURST, 0xFFFFFFFFU, BURST_A - 1)) return;
    const uint32_t c = DWT->CYCCNT;
    wait_until(c + (uint32_t)(PAUSE_PS / 1000000ULL) * cpu);
    read_slots(h, r, CP_ID_MAIN, 0xFFU, SYNC_SLOT_MOD);
}

/* ---------------- public ---------------- */

void cp_result_free(CpResult* r) {
    if(r->amp) free(r->amp);
    memset(r, 0, sizeof(*r));
}

/* Plays the wake sequence (gap, burst, pause) by DMA. Starts and ends with the SPI pins in use. */
static void wake_sequence(const FuriHalSpiBusHandle* h, uint32_t warmup_ms, CpResult* r) {
    st = malloc(sizeof(CpState));
    memset(st, 0, sizeof(CpState));
    st->q_dip = ps_to_q16(DIP_NS * 1000ULL);
    st->q_slot_off = ps_to_q16(SLOT_PS - DIP_NS * 1000ULL);
    /* a short tail, so the slot loop starts soon after the pause. 5 us per entry gives the refill
     * interrupt the same load as 10 us slots (2 entries each); 2 us overloaded it and locked up
     * the Flipper. */
    st->q_idle = ps_to_q16(5000000ULL);

    /* --- transparent mode --- */
    st25r3916_direct_cmd(h, ST25R3916_CMD_TRANSPARENT_MODE);
    furi_hal_spi_bus_handle_deinit(h); /* SPI pins -> GPIO; MOSI driven low */
    furi_hal_gpio_write(&gpio_spi_r_mosi, false); /* no modulation */
    furi_hal_gpio_init(&gpio_nfc_irq_rfid_pull, GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);
    furi_hal_gpio_write(&gpio_ext_pa7, true);
    furi_hal_gpio_init(&gpio_ext_pa7, GpioModeOutputPushPull, GpioPullNo, GpioSpeedVeryHigh);

    fill(0, RING);

    /* --- TIM2: sequence clock --- */
    furi_hal_bus_enable(FuriHalBusTIM2);
    LL_TIM_DisableCounter(TIM2);
    LL_TIM_SetCounterMode(TIM2, LL_TIM_COUNTERMODE_UP);
    LL_TIM_SetClockDivision(TIM2, LL_TIM_CLOCKDIVISION_DIV1);
    LL_TIM_SetPrescaler(TIM2, 0);
    LL_TIM_DisableARRPreload(TIM2);
    LL_TIM_SetAutoReload(TIM2, 0xFFFFFFFFUL);
    LL_TIM_SetCounter(TIM2, 0);

    dma_cfg(
        DMA1,
        LL_DMA_CHANNEL_1,
        TX_WORD_CIRC | LL_DMA_PRIORITY_VERYHIGH,
        (uint32_t)&GPIOB->BSRR,
        (uint32_t)st->bsrr_b,
        RING,
        LL_DMAMUX_REQ_TIM2_UP);
    dma_cfg(
        DMA1,
        LL_DMA_CHANNEL_2,
        TX_WORD_CIRC | LL_DMA_PRIORITY_HIGH,
        (uint32_t)&TIM2->ARR,
        (uint32_t)st->arr,
        RING,
        LL_DMAMUX_REQ_TIM2_UP);
    dma_cfg(
        DMA1,
        LL_DMA_CHANNEL_3,
        TX_WORD_CIRC | LL_DMA_PRIORITY_HIGH,
        (uint32_t)&GPIOA->BSRR,
        (uint32_t)st->bsrr_a,
        RING,
        LL_DMAMUX_REQ_TIM2_UP);
    LL_DMA_ClearFlag_GI1(DMA1);
    LL_DMA_ClearFlag_GI2(DMA1);
    LL_DMA_ClearFlag_GI3(DMA1);

    furi_hal_interrupt_set_isr_ex(
        FuriHalInterruptIdDma1Ch2, FuriHalInterruptPriorityHighest, tx_dma_isr, NULL);
    LL_DMA_EnableIT_HT(DMA1, LL_DMA_CHANNEL_2);
    LL_DMA_EnableIT_TC(DMA1, LL_DMA_CHANNEL_2);

    LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_1);
    LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_2);
    LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_3);
    LL_TIM_EnableDMAReq_UPDATE(TIM2);

    uint32_t t0 = furi_get_tick();
    FURI_CRITICAL_ENTER();
    LL_TIM_EnableCounter(TIM2);
    LL_TIM_GenerateEvent_UPDATE(TIM2); /* loads entry 0 */
    FURI_CRITICAL_EXIT();

    /* expected: ~6.4 ms */
    const uint32_t timeout = 287 + warmup_ms;
    while(!st->done && (furi_get_tick() - t0) < timeout)
        furi_thread_yield(); /* start the slot loop right after the pause */
    if(!st->done) r->error = "Sequence did not finish (timeout)";

    /* --- stop --- */
    LL_TIM_DisableCounter(TIM2);
    LL_TIM_DisableDMAReq_UPDATE(TIM2);
    LL_DMA_DisableIT_HT(DMA1, LL_DMA_CHANNEL_2);
    LL_DMA_DisableIT_TC(DMA1, LL_DMA_CHANNEL_2);
    for(uint32_t ch = LL_DMA_CHANNEL_1; ch <= LL_DMA_CHANNEL_3; ch++) {
        LL_DMA_DisableChannel(DMA1, ch);
    }
    LL_DMA_ClearFlag_GI1(DMA1);
    LL_DMA_ClearFlag_GI2(DMA1);
    LL_DMA_ClearFlag_GI3(DMA1);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdDma1Ch2, NULL, NULL);
    furi_hal_bus_disable(FuriHalBusTIM2);

    /* --- leave transparent mode, field off --- */
    furi_hal_gpio_write(&gpio_spi_r_mosi, false);
    furi_hal_gpio_write(&gpio_ext_pa7, true);
    furi_hal_spi_bus_handle_init(h);
    st25r3916_direct_cmd(h, ST25R3916_CMD_UNMASK_RECEIVE_DATA);

    if(st->underruns) FURI_LOG_W(TAG, "wake sequence: %lu late refills", st->underruns);
    free(st);
    st = NULL;
}

static bool run(uint32_t warmup_ms, bool id, CpResult* r) {
    memset(r, 0, sizeof(*r));
    const FuriHalSpiBusHandle* h = &furi_hal_spi_bus_handle_nfc;
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) {
        r->error = "NFC is busy";
        return false;
    }
    furi_hal_nfc_low_power_mode_stop();
    furi_hal_nfc_set_mode(FuriHalNfcModePoller, FuriHalNfcTechIso14443a);
    uint8_t saved[6];
    st25r3916_read_reg(h, ST25R3916_REG_RX_CONF1, &saved[0]);
    st25r3916_read_reg(h, ST25R3916_REG_RX_CONF2, &saved[1]);
    st25r3916_read_reg(h, ST25R3916_REG_RX_CONF3, &saved[2]);
    st25r3916_read_reg(h, ST25R3916_REG_RX_CONF4, &saved[3]);
    st25r3916_read_reg(h, ST25R3916_REG_MODE, &saved[4]);
    st25r3916_read_reg(h, ST25R3916_REG_TX_DRIVER, &saved[5]);
    furi_hal_nfc_poller_field_on();
    furi_delay_ms(warmup_ms);

    if(id) {
        /* as wake_sequence does; the first stops the receiver's edges from raising interrupts */
        furi_hal_gpio_init(&gpio_nfc_irq_rfid_pull, GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);
        furi_hal_gpio_init(&gpio_ext_pa7, GpioModeOutputPushPull, GpioPullNo, GpioSpeedVeryHigh);
    } else
        wake_sequence(h, warmup_ms, r);
    if(!r->error) {
        const uint32_t slots = id ? CP_ID_BURST + CP_ID_MAIN : CP_SLOTS;
        r->amp = malloc(slots);
        memset(r->amp, 0, slots);
        if(slots_prepare(h, r)) {
            if(id)
                id_loop(h, r);
            else
                read_slots(h, r, slots, 0xFFU, SYNC_SLOT_MOD);
        }
    }
    furi_hal_gpio_init(&gpio_ext_pa7, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(
        &gpio_nfc_irq_rfid_pull, GpioModeInterruptRise, GpioPullDown, GpioSpeedVeryHigh);
    st25r3916_clear_reg_bits(h, ST25R3916_REG_OP_CONTROL, ST25R3916_REG_OP_CONTROL_tx_en);
    /* put back what this read changed, so reads don't affect each other */
    st25r3916_write_reg(h, ST25R3916_REG_RX_CONF1, saved[0]);
    st25r3916_write_reg(h, ST25R3916_REG_RX_CONF2, saved[1]);
    st25r3916_write_reg(h, ST25R3916_REG_RX_CONF3, saved[2]);
    st25r3916_write_reg(h, ST25R3916_REG_RX_CONF4, saved[3]);
    st25r3916_write_reg(h, ST25R3916_REG_MODE, saved[4]);
    st25r3916_write_reg(h, ST25R3916_REG_TX_DRIVER, saved[5]);
    furi_hal_nfc_reset_mode();
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();

    return r->error == NULL;
}

bool cp_capture_run(uint32_t warmup_ms, CpResult* r) {
    return run(warmup_ms, false, r);
}

bool cp_capture_id(uint32_t warmup_ms, CpResult* r) {
    return run(warmup_ms, true, r);
}
