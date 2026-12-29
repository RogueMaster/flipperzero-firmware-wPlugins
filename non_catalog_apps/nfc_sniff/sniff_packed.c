/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_packed.h"
#include <furi_hal.h>
#include <stm32wbxx_ll_rcc.h>
#include <stm32wbxx_ll_dmamux.h>
#include <string.h>

/* The speed is in the decoder and the ring copy, both in other files. Keep the rest
 * small so the capture ring can be larger. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#define PACKED_PB3           (1U << 3)
#define PACKED_PB3_MODE_MASK (3U << 6)
#define PACKED_PB3_AF_MASK   (15U << 12)
#define PACKED_PA5_AF_MASK   (15U << 20)

typedef struct {
    uint32_t mode, pull, speed, type, af, output, power_up, power_down, nfc_af;
} PackedClockPin;

static PackedClockPin packed_clock_save(void) {
    return (PackedClockPin){
        .mode = GPIOB->MODER & PACKED_PB3_MODE_MASK,
        .pull = GPIOB->PUPDR & PACKED_PB3_MODE_MASK,
        .speed = GPIOB->OSPEEDR & PACKED_PB3_MODE_MASK,
        .type = GPIOB->OTYPER & PACKED_PB3,
        .af = GPIOB->AFR[0] & PACKED_PB3_AF_MASK,
        .output = GPIOB->ODR & PACKED_PB3,
        .power_up = PWR->PUCRB & PACKED_PB3,
        .power_down = PWR->PDCRB & PACKED_PB3,
        .nfc_af = GPIOA->AFR[0] & PACKED_PA5_AF_MASK,
    };
}

static bool packed_clock_restore(const PackedClockPin* saved) {
    /* Restore PB3 fields and PA5's AF selector without clobbering other pins.
     * Producer is reset. Restore mode last to avoid driving a stale function. */
    FURI_CRITICAL_ENTER();
    GPIOB->BSRR = saved->output ? PACKED_PB3 : PACKED_PB3 << 16;
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~PACKED_PB3_AF_MASK) | saved->af;
    GPIOB->PUPDR = (GPIOB->PUPDR & ~PACKED_PB3_MODE_MASK) | saved->pull;
    GPIOB->OSPEEDR = (GPIOB->OSPEEDR & ~PACKED_PB3_MODE_MASK) | saved->speed;
    GPIOB->OTYPER = (GPIOB->OTYPER & ~PACKED_PB3) | saved->type;
    PWR->PUCRB = (PWR->PUCRB & ~PACKED_PB3) | saved->power_up;
    PWR->PDCRB = (PWR->PDCRB & ~PACKED_PB3) | saved->power_down;
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~PACKED_PA5_AF_MASK) | saved->nfc_af;
    GPIOB->MODER = (GPIOB->MODER & ~PACKED_PB3_MODE_MASK) | saved->mode;
    __DSB();
    FURI_CRITICAL_EXIT();
    const PackedClockPin actual = packed_clock_save();
    return actual.mode == saved->mode && actual.pull == saved->pull &&
           actual.speed == saved->speed && actual.type == saved->type && actual.af == saved->af &&
           actual.output == saved->output && actual.power_up == saved->power_up &&
           actual.power_down == saved->power_down && actual.nfc_af == saved->nfc_af;
}

static uint32_t packed_hash(const volatile uint8_t* bytes, size_t count) {
    uint32_t hash = 2166136261U;
    for(size_t i = 0; i < count; i++)
        hash = (hash ^ bytes[i]) * 16777619U;
    return hash;
}

uint64_t sniff_packed_cursor_update(
    SniffDmaCursor* c,
    uint32_t capacity,
    uint32_t remaining,
    uint32_t cycles) {
    const uint32_t position = remaining && remaining <= capacity ? capacity - remaining : 0;
    uint64_t delta = position >= c->write_pos ? position - c->write_pos :
                                                capacity - c->write_pos + position;
    /* One packed byte per 256 core cycles at 64 MHz / SPI divisor 32. DWT
     * resolves missed circular laps; it is never the raw write cursor. */
    const uint32_t expected = (cycles - c->cycles) >> 8;
    if(expected > delta + capacity / 2U)
        delta += ((expected - (uint32_t)delta + capacity / 2U) / capacity) * capacity;
    c->total += delta;
    c->write_pos = position;
    c->cycles = cycles;
    return c->total;
}

typedef struct {
    SniffDmaCursor cursor;
    uint64_t read;
    uint32_t read_pos, last_tick, last_yield, last_progress;
} PackedConsumer;

static uint64_t packed_position(PackedConsumer* c, uint32_t capacity) {
    uint32_t left, cycles;
    {
        FURI_CRITICAL_ENTER();
        left = DMA1_Channel1->CNDTR;
        cycles = DWT->CYCCNT;
        FURI_CRITICAL_EXIT();
    }
    return sniff_packed_cursor_update(&c->cursor, capacity, left, cycles);
}

static void packed_loss(
    PackedConsumer* c,
    SniffPackedStream* stream,
    SniffPackedLiveStats* live,
    uint64_t resume,
    uint8_t cause) {
    const uint64_t skipped = resume - c->read;
    SniffPackedLoss event = {
        .sample = resume * 8U,
        .skipped_bytes = skipped > UINT32_MAX ? UINT32_MAX : skipped,
        .cause = cause};
    live->overruns++;
    if(skipped > live->max_backlog_bytes)
        live->max_backlog_bytes = skipped > UINT32_MAX ? UINT32_MAX : skipped;
    live->discarded_bytes += skipped;
    live->last_loss = event;
    if(live->loss_count < SNIFF_PACKED_LOSSES) live->losses[live->loss_count++] = event;
    c->read = resume;
    sniff_packed_stream_gap(stream, resume);
}

static bool packed_feed(
    PackedConsumer* c,
    SniffPackedStream* stream,
    SniffPackedLiveStats* live,
    uint8_t* input,
    size_t n) {
    const uint32_t began = DWT->CYCCNT;
    const uint64_t before = sniff_packed_stream_position(stream);
    const bool more = sniff_packed_stream_feed(stream, input, n);
    const uint32_t elapsed = DWT->CYCCNT - began;
    live->decode_cycles += elapsed;
    live->feed_calls++;
    if(elapsed > live->max_feed_cycles) live->max_feed_cycles = elapsed;
    const uint64_t consumed = sniff_packed_stream_position(stream) - before;
    c->read += consumed;
    live->consumed_bytes += consumed;
    return more;
}

static void packed_live_run(
    uint8_t* ring,
    uint32_t capacity,
    SniffCaptureStats* capture,
    SniffPackedStats* packed,
    SniffPackedStream* stream,
    SniffPackedLiveStats* live,
    PackedConsumer* c,
    bool (*cancelled)(void*),
    void* context,
    uint32_t started) {
    uint8_t* input = sniff_packed_stream_input(stream);
    for(;;) {
        const uint32_t tick = furi_get_tick();
        const uint32_t before = c->cursor.cycles;
        const uint64_t old_total = c->cursor.total;
        const uint64_t written = packed_position(c, capacity);
        const uint32_t poll_gap = c->cursor.cycles - before;
        if(poll_gap > live->max_poll_cycles) live->max_poll_cycles = poll_gap;
        if(tick - c->last_tick >= 1000U) {
            /* DWT can wrap during an unbounded scheduler stall. Do not decode
             * further data with a possibly false absolute time origin. */
            live->timeline_valid = false;
            packed_loss(c, stream, live, written, SniffPackedLossStall);
            strcpy(capture->error, "Packed polling stall");
            break;
        }
        c->last_tick = tick;
        if(written != old_total)
            c->last_progress = tick;
        else if(tick - c->last_progress >= 5U) {
            strcpy(capture->error, "Packed DMA stalled");
            break;
        }
        packed->spi_status |= SPI1->SR;
        if((DMA1->ISR & DMA_ISR_TEIF1) || (packed->spi_status & (SPI_SR_OVR | SPI_SR_MODF))) {
            packed_loss(c, stream, live, written, SniffPackedLossHardware);
            strcpy(capture->error, "Packed DMA/SPI error");
            break;
        }
        uint64_t backlog = written - c->read;
        if(backlog > live->max_backlog_bytes)
            live->max_backlog_bytes = backlog > UINT32_MAX ? UINT32_MAX : backlog;
        if(backlog > live->backlog_limit_bytes) {
            packed_loss(c, stream, live, written, SniffPackedLossBacklog);
            c->read_pos = c->cursor.write_pos;
            backlog = 0;
        }
        if(cancelled(context)) {
            live->stop_reason = SniffStopRequested;
            break;
        }
        if(backlog >= 256U) {
            size_t n = backlog < SNIFF_PACKED_FEED_BYTES ? backlog : SNIFF_PACKED_FEED_BYTES;
            if(n > capacity - c->read_pos) n = capacity - c->read_pos;
            const uint32_t began = DWT->CYCCNT;
            sniff_copy_samples(input, ring + c->read_pos, n);
            __DMB();
            const uint64_t after = packed_position(c, capacity);
            const uint32_t elapsed = DWT->CYCCNT - began;
            live->copy_cycles += elapsed;
            if(elapsed > live->max_copy_cycles) live->max_copy_cycles = elapsed;
            if(after - c->read >= capacity) {
                packed_loss(c, stream, live, after, SniffPackedLossCopy);
                c->read_pos = c->cursor.write_pos;
            } else {
                if(!packed_feed(c, stream, live, input, n)) {
                    live->stop_reason = SniffStopFull;
                    break;
                }
                c->read_pos = sniff_ring_advance(c->read_pos, n, capacity);
            }
        }
        /* Periodic one-tick blocks also guarantee delivery of OK/Back during
         * a dense train, rather than starving the normal-priority input app. */
        if(backlog < 256U || tick - c->last_yield >= 20U) {
            furi_delay_tick(1);
            c->last_yield = furi_get_tick();
        }
        live->elapsed_ms = tick - started;
    }
}

static bool packed_finish(SniffPackedStream* stream, SniffPackedLiveStats* live) {
    const uint32_t began = DWT->CYCCNT;
    const bool ok = sniff_packed_stream_finish(stream);
    live->finish_cycles = DWT->CYCCNT - began;
    return ok;
}

static bool packed_live_tail(
    uint8_t* ring,
    uint32_t capacity,
    SniffPackedStream* stream,
    SniffPackedLiveStats* live,
    PackedConsumer* c) {
    const uint64_t written = c->cursor.total;
    uint8_t* input = sniff_packed_stream_input(stream);
    if(!live->timeline_valid) {
        live->discarded_bytes += written - c->read;
        c->read = written;
        return packed_finish(stream, live);
    }
    if(written - c->read > capacity) {
        packed_loss(c, stream, live, written - capacity, SniffPackedLossTail);
        c->read_pos = c->cursor.write_pos;
    }
    while(c->read < written && live->stop_reason != SniffStopFull) {
        size_t n = written - c->read < SNIFF_PACKED_FEED_BYTES ? written - c->read :
                                                                 SNIFF_PACKED_FEED_BYTES;
        if(n > capacity - c->read_pos) n = capacity - c->read_pos;
        memcpy(input, ring + c->read_pos, n);
        if(!packed_feed(c, stream, live, input, n)) {
            live->stop_reason = SniffStopFull;
            break;
        }
        c->read_pos = sniff_ring_advance(c->read_pos, n, capacity);
    }
    /* Log-full stopping can leave unread raw samples. Account separately;
     * this is capacity, not a DMA loss or a reason to join partial frames. */
    live->unprocessed_bytes = written - c->read;
    return packed_finish(stream, live);
}

static void packed_reverse(uint8_t* bytes, size_t n) {
    for(size_t i = 0; i < n / 2U; i++) {
        const uint8_t value = bytes[i];
        bytes[i] = bytes[n - 1U - i];
        bytes[n - 1U - i] = value;
    }
}

bool sniff_capture_packed_live(
    uint8_t* allocation,
    uint32_t capacity,
    SniffCaptureStats* capture,
    SniffPackedStats* packed,
    SniffPackedStream* stream,
    SniffPackedLiveStats* live,
    bool (*cancelled)(void*),
    void* context) {
    if(!stream || !live) return false;
    memset(capture, 0, sizeof(*capture));
    memset(packed, 0, sizeof(*packed));
    memset(live, 0, sizeof(*live));
    live->timeline_valid = true;
    live->backlog_limit_bytes = sniff_ring_backlog_limit(capacity);
    if(capacity < SNIFF_RING_SIZE || capacity > SNIFF_RING_MAX || (capacity & 3U)) {
        strcpy(capture->error, "Invalid packed size");
        return false;
    }
    const FuriHalSpiBusHandle* spi = &furi_hal_spi_bus_handle_nfc;
    if(!furi_hal_bus_is_enabled(FuriHalBusSPI1) || spi->bus->current_handle != spi ||
       !furi_hal_bus_is_enabled(FuriHalBusDMA1) || !furi_hal_bus_is_enabled(FuriHalBusDMAMUX1) ||
       furi_hal_bus_is_enabled(FuriHalBusTIM2) ||
       (DMA1_Channel1->CCR & (DMA_CCR_EN | DMA_CCR_TCIE | DMA_CCR_HTIE | DMA_CCR_TEIE)) ||
       (DMA1->ISR & 0x0FU)) {
        strcpy(capture->error, "Packed hardware busy");
        return false;
    }
    if(SystemCoreClock != SNIFF_TIMER_HZ || LL_RCC_GetAPB2Prescaler() != LL_RCC_APB2_DIV_1 ||
       !(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk)) {
        strcpy(capture->error, "Packed clock mismatch");
        return false;
    }
    if((SPI1->SR & (SPI_SR_BSY | SPI_SR_FRLVL | SPI_SR_FTLVL | SPI_SR_OVR | SPI_SR_MODF)) ||
       (SPI1->CR2 &
        (SPI_CR2_RXDMAEN | SPI_CR2_TXDMAEN | SPI_CR2_RXNEIE | SPI_CR2_TXEIE | SPI_CR2_ERRIE))) {
        strcpy(capture->error, "SPI not idle");
        return false;
    }
    const PackedClockPin clock_pin = packed_clock_save();
    const uint32_t pb3_mode = clock_pin.mode >> 6;
    /* Do not steal an output, alternate function, locked pin or live PB3 IRQ.
     * EXTI3 normally belongs to the OK button PH3; preserve that mapping. */
    if((pb3_mode != 0U && pb3_mode != 3U) || (GPIOB->LCKR & PACKED_PB3) ||
       (((SYSCFG->EXTICR[0] >> 12) & 15U) == 1U && (EXTI->IMR1 & PACKED_PB3))) {
        strcpy(capture->error, "PB3 clock pin busy");
        return false;
    }
    uint8_t* bytes = allocation + SNIFF_GUARD_SIZE;
    memset(allocation, 0xA5, capacity + 2U * SNIFF_GUARD_SIZE);
    packed->capacity_bytes = capacity;
    const uint32_t cr1 = SPI1->CR1, cr2 = SPI1->CR2, crcpr = SPI1->CRCPR;
    const uint32_t ccr = DMA1_Channel1->CCR, cndtr = DMA1_Channel1->CNDTR;
    const uint32_t cpar = DMA1_Channel1->CPAR, cmar = DMA1_Channel1->CMAR;
    const uint32_t mux = DMAMUX1_Channel0->CCR;
    const FuriThreadPriority priority = furi_thread_get_current_priority();

    /* Receive-only SPI samples only when its clock reaches a pin. Put SPI1_SCK
     * on spare PB3, while NFC SCLK (PA5) stays pulled high: SCLK controls the
     * ST25 transparent receiver and must not carry this clock.
     * PB3 is external pin 5; leave it disconnected. MOSI stays low, BSS high. */
    furi_hal_gpio_write(spi->cs, true);
    furi_hal_gpio_init(spi->cs, GpioModeOutputPushPull, GpioPullNo, GpioSpeedVeryHigh);
    SPI1->CR1 = 0;
    /* Explicitly deselect PA5's stale AF5 selector as well as its GPIO mode,
     * so PB3 is the only configured SPI1_SCK input route. Keep PA5's level. */
    {
        FURI_CRITICAL_ENTER();
        GPIOA->AFR[0] &= ~PACKED_PA5_AF_MASK;
        FURI_CRITICAL_EXIT();
    }
    furi_hal_gpio_init_ex(
        spi->miso, GpioModeAltFunctionPushPull, GpioPullNo, GpioSpeedVeryHigh, GpioAltFn5SPI1);
    furi_hal_gpio_init_ex(
        &gpio_ext_pb3, GpioModeAltFunctionPushPull, GpioPullNo, GpioSpeedVeryHigh, GpioAltFn5SPI1);
    SPI1->CR2 = (7U << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH | SPI_CR2_RXDMAEN;
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_RXONLY | SPI_CR1_BR_2;
    DMA1_Channel1->CCR = 0;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DMAMUX1_Channel0->CCR = LL_DMAMUX_REQ_SPI1_RX;
    DMA1_Channel1->CPAR = (uint32_t)(uintptr_t)&SPI1->DR;
    DMA1_Channel1->CMAR = (uint32_t)(uintptr_t)bytes;
    DMA1_Channel1->CNDTR = capacity;
    DMA1_Channel1->CCR = DMA_CCR_PL_1 | DMA_CCR_MINC | DMA_CCR_CIRC;
    furi_thread_set_current_priority(FuriThreadPriorityHigh);
    const uint32_t began_tick = furi_get_tick();
    uint32_t began_cycles;
    {
        FURI_CRITICAL_ENTER();
        __DMB();
        DMA1_Channel1->CCR |= DMA_CCR_EN;
        began_cycles = DWT->CYCCNT;
        SPI1->CR1 |= SPI_CR1_SPE;
        FURI_CRITICAL_EXIT();
    }
    packed->active_cr1 = SPI1->CR1;
    packed->active_cr2 = SPI1->CR2;
    packed->active_dma_ccr = DMA1_Channel1->CCR;
    packed->active_dmamux = DMAMUX1_Channel0->CCR;
    /* No GUI/SD/logging, callback registration, IRQ masking, or allocation while
     * DMA is active. It can only write inside the ring, even if this thread stalls. */
    PackedConsumer consumer = {
        .cursor = {.cycles = began_cycles},
        .last_tick = began_tick,
        .last_yield = began_tick,
        .last_progress = began_tick};
    packed_live_run(
        bytes, capacity, capture, packed, stream, live, &consumer, cancelled, context, began_tick);
    packed->stop_status = SPI1->SR;
    /* Disconnect producer, requests, then DMA. Never return an armed buffer. */
    SPI1->CR1 &= ~SPI_CR1_SPE;
    SPI1->CR2 &= ~SPI_CR2_RXDMAEN;
    DMA1_Channel1->CCR &= ~DMA_CCR_EN;
    __DSB();
    furi_check(!(DMA1_Channel1->CCR & DMA_CCR_EN));
    const uint32_t final_cycles = DWT->CYCCNT;
    packed->elapsed_cycles = final_cycles - began_cycles;
    capture->remaining = DMA1_Channel1->CNDTR;
    capture->dma_flags = DMA1->ISR & 0x0FU;
    live->active_decode_cycles = live->decode_cycles;
    live->produced_bytes =
        sniff_packed_cursor_update(&consumer.cursor, capacity, capture->remaining, final_cycles);
    capture->count = live->produced_bytes < capacity ? live->produced_bytes : capacity;
    packed->transferred_bytes = capture->count;
    live->raw_start_sample = (live->produced_bytes - capture->count) * 8U;
    live->elapsed_ms = furi_get_tick() - began_tick;
    if(capture->error[0]) live->stop_reason = SniffStopError;
    capture->stopped = !(SPI1->CR1 & SPI_CR1_SPE) && !(SPI1->CR2 & SPI_CR2_RXDMAEN) &&
                       !(DMA1_Channel1->CCR & DMA_CCR_EN);

    /* Finish any partial byte, drain FIFO with a bounded wait, then reset this
     * exclusively owned SPI peripheral before restoring its original registers.
     * DMA/DMAMUX controllers and TIM2 are never reset, enabled or gated here. */
    const uint32_t stop_began = DWT->CYCCNT;
    for(unsigned spins = 0;
        spins < 6400U && (SPI1->SR & SPI_SR_BSY) && DWT->CYCCNT - stop_began < 6400U;
        spins++) {
    }
    packed->spi_status |= SPI1->SR;
    for(unsigned i = 0; i < 4U && (SPI1->SR & SPI_SR_RXNE); i++) {
        (void)*(volatile uint8_t*)&SPI1->DR;
        packed->drained_bytes++;
    }
    (void)SPI1->SR;
    const uint32_t hash = packed_hash(bytes, capacity);
    const uint32_t remaining = DMA1_Channel1->CNDTR;
    furi_delay_ms(20);
    capture->stable = hash == packed_hash(bytes, capacity) && remaining == DMA1_Channel1->CNDTR &&
                      !(DMA1_Channel1->CCR & DMA_CCR_EN) && !(SPI1->CR1 & SPI_CR1_SPE);
    capture->guards = true;
    for(size_t i = 0; i < SNIFF_GUARD_SIZE; i++)
        if(allocation[i] != 0xA5 || bytes[capacity + i] != 0xA5) capture->guards = false;
    packed->pins_held = furi_hal_gpio_read(spi->cs) && furi_hal_gpio_read(spi->sck) &&
                        !furi_hal_gpio_read(spi->mosi);
    furi_hal_bus_reset(FuriHalBusSPI1);
    packed->clock_pin_restored = packed_clock_restore(&clock_pin);
    SPI1->CRCPR = crcpr;
    SPI1->CR2 = cr2;
    SPI1->CR1 = cr1;
    packed->spi_restored = SPI1->CR1 == cr1 && SPI1->CR2 == cr2 && SPI1->CRCPR == crcpr &&
                           !(SPI1->SR & (SPI_SR_BSY | SPI_SR_FRLVL | SPI_SR_FTLVL | SPI_SR_OVR));
    furi_hal_gpio_init(spi->miso, GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);
    furi_hal_gpio_init(spi->cs, GpioModeInput, GpioPullUp, GpioSpeedLow);
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DMAMUX1_Channel0->CCR = mux;
    DMA1_Channel1->CNDTR = cndtr;
    DMA1_Channel1->CPAR = cpar;
    DMA1_Channel1->CMAR = cmar;
    DMA1_Channel1->CCR = ccr;
    packed->dma_restored = DMA1_Channel1->CCR == ccr && DMA1_Channel1->CNDTR == cndtr &&
                           DMA1_Channel1->CPAR == cpar && DMA1_Channel1->CMAR == cmar &&
                           DMAMUX1_Channel0->CCR == mux;
    packed->tim2_untouched = !furi_hal_bus_is_enabled(FuriHalBusTIM2);
    capture->stopped &= packed->spi_restored && packed->dma_restored && packed->tim2_untouched &&
                        packed->clock_pin_restored;
    furi_thread_set_current_priority(priority);
    /* No producer or peripheral ownership remains: safely flush the last
     * stable bytes before rotating the raw ring for the file export. */
    if(!packed_live_tail(bytes, capacity, stream, live, &consumer)) {
        strcpy(capture->error, "Packed decoder error");
        live->stop_reason = SniffStopError;
    }
    if(live->produced_bytes >= capacity && consumer.cursor.write_pos) {
        packed_reverse(bytes, consumer.cursor.write_pos);
        packed_reverse(bytes + consumer.cursor.write_pos, capacity - consumer.cursor.write_pos);
        packed_reverse(bytes, capacity);
    }
    if(live->overruns && !capture->error[0]) strcpy(capture->error, "Packed sample loss");

    uint32_t run = 0;
    bool previous = false;
    for(uint32_t i = 0; i < capture->count; i++) {
        for(unsigned bit = 0; bit < 8U; bit++) {
            const bool level = (bytes[i] & (0x80U >> bit)) != 0;
            capture->high += level;
            if((i || bit) && level != previous) {
                capture->edges++;
                run = 0;
            }
            if(++run > capture->max_run) capture->max_run = run;
            previous = level;
        }
    }
    capture->complete = !capture->error[0] && !(capture->dma_flags & DMA_ISR_TEIF1) &&
                        !(packed->spi_status & (SPI_SR_OVR | SPI_SR_MODF));
    const bool ok = capture->complete && capture->stopped && capture->stable && capture->guards &&
                    packed->pins_held;
    if(!ok && !capture->error[0]) strcpy(capture->error, "Packed check failed");
    return ok;
}
