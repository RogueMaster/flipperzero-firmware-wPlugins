// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: gray levels on the 1-bit LCD in step with its scan
 * (tried out in port/graylab).
 *
 * The ST7567 shows its RAM line by line, 65 lines a frame, by an oscillator of
 * its own. Its rate and its phase are known here (the calibration: rate1000,
 * restart_us from its wake to the first line), so each of the 8 pages of its
 * RAM is written while the scan is half a screen away: every line shows every
 * subframe once, and a page may come 5.8 ms early or late unseen. So nothing
 * spins for an exact moment, the bus is held for a page at a time (0.2 ms, the
 * SD card has it in between), and a late page costs nothing.
 *
 * A level is dark in k of n subframes, n up to 5: the slowest blink is 15 Hz.
 * How dark that looks is computed from the pixel's two times, to darken and to
 * lighten (the calibration too), by the setup plugin (gray_tone.c).
 *
 * The time is TIM17's (a microsecond a tick, the crystal's; the firmware uses
 * it only for RFID and iButton): the cycle counter stands when the CPU sleeps.
 */

#include <furi.h>
#include <furi_hal.h>
#include <stm32wbxx_ll_spi.h>
#include <stm32wbxx_ll_tim.h>

#include "gray_display.h"
#include "gray_planes.h"

#define TAG     "GraySync"
#define TIMER   TIM17
#define LATE_US 5000 // later than this, a page may meet the scan

struct GrayDisplay {
    Gui* gui;
    Canvas* canvas;
    FuriThread* thread;
    FuriThreadId thread_id;
    FuriMutex* mutex; // guards what follows
    GrayConfig config;
    TileLevel levels[MAX_LEVELS];
    int32_t shift;
    GrayOverlay overlay;
    void* overlay_context;

    const uint8_t* frame;
    uint8_t x0; // the first column (4 when turned for left hands)
    volatile bool stop, stripe, restart;
#if defined FZ_RAM_BUILD
    volatile bool still; // screenshot mode
#endif
    volatile uint16_t actual_rate;
    volatile uint32_t build_us, commit_us, spin_us; // a subframe's, over the last second
    volatile uint32_t late_worst_us, late_count;
    uint32_t spin;

    bool timer; // TIM17 is ours (else the ticks, 1 ms)
    uint32_t time, tick; // the last time_us and its tick
    uint16_t count; // the timer then
};

void gray_frame_put(uint8_t* frame, int x, int y, uint8_t level) {
    fz_frame_put(frame, x, y, level);
}

// ---- time ----------------------------------------------------------------
static void timer_isr(void* context) {
    GrayDisplay* d = context;
    if(LL_TIM_IsActiveFlag_CC1(TIMER)) {
        LL_TIM_ClearFlag_CC1(TIMER);
        LL_TIM_DisableIT_CC1(TIMER);
        furi_thread_flags_set(d->thread_id, 1);
    }
}

static void timer_start(GrayDisplay* d) {
    d->tick = furi_get_tick();
    d->timer = !furi_hal_bus_is_enabled(FuriHalBusTIM17);
    if(!d->timer) return;
    furi_hal_bus_enable(FuriHalBusTIM17);
    LL_TIM_SetPrescaler(TIMER, 64 - 1); // 64 MHz to 1 MHz
    LL_TIM_SetAutoReload(TIMER, 0xFFFF);
    LL_TIM_GenerateEvent_UPDATE(TIMER); // (the prescaler takes effect)
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1TrgComTim17, timer_isr, d);
    LL_TIM_EnableCounter(TIMER);
}

static void timer_stop(GrayDisplay* d) {
    if(!d->timer) return;
    LL_TIM_DisableIT_CC1(TIMER);
    furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1TrgComTim17, NULL, NULL);
    LL_TIM_DisableCounter(TIMER);
    furi_hal_bus_disable(FuriHalBusTIM17);
}

// Microseconds, 32 bits. The timer's 16 turn over every 65 ms: how many turns
// went by since the last look, the ticks tell.
static uint32_t time_us(GrayDisplay* d) {
    const uint32_t tick = furi_get_tick(), ms = tick - d->tick;
    d->tick = tick;
    if(!d->timer) return d->time += ms * 1000;
    const uint16_t count = LL_TIM_GetCounter(TIMER), part = count - d->count;
    d->count = count;
    const uint32_t about = ms * 1000 + 32768;
    d->time += part + (about > part ? (about - part) & ~0xFFFFu : 0);
    return d->time;
}

// Sleeps until `at`; spins the last microseconds only if it has to be exact.
static void wait_until(GrayDisplay* d, uint32_t at, bool exact) {
    int32_t left;
    while((left = at - time_us(d)) > (exact ? 60 : 20)) {
        if(!d->timer) {
            furi_delay_tick(1);
            continue;
        }
        if(left > 40000) left = 40000;
        furi_thread_flags_clear(1);
        FURI_CRITICAL_ENTER();
        LL_TIM_OC_SetCompareCH1(
            TIMER, (uint16_t)(LL_TIM_GetCounter(TIMER) + left - (exact ? 40 : 0)));
        LL_TIM_ClearFlag_CC1(TIMER);
        LL_TIM_EnableIT_CC1(TIMER);
        FURI_CRITICAL_EXIT();
        furi_thread_flags_wait(1, FuriFlagWaitAny, furi_ms_to_ticks(left / 1000 + 2));
        LL_TIM_DisableIT_CC1(TIMER);
    }
    if(!exact) return;
    const uint32_t from = time_us(d);
    while((int32_t)(at - time_us(d)) > 0) {
    }
    d->spin += time_us(d) - from;
}

// ---- the LCD -------------------------------------------------------------
static void lcd_begin(void) {
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_display);
    // 8 MHz (the firmware's 4; the ST7567 takes 10), deselected while the SPI
    // is off and on again: a stray clock edge cannot shift the bits
    SPI_TypeDef* spi = furi_hal_spi_bus_handle_display.bus->spi;
    furi_hal_gpio_write(&gpio_display_cs, true);
    LL_SPI_Disable(spi);
    LL_SPI_SetBaudRatePrescaler(spi, LL_SPI_BAUDRATEPRESCALER_DIV8);
    LL_SPI_Enable(spi);
    furi_hal_gpio_write(&gpio_display_cs, false);
}

static void lcd_command(const uint8_t* cmd, size_t n) {
    lcd_begin();
    furi_hal_gpio_write(&gpio_display_di, false);
    furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, cmd, n, 100);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_display);
}

static void lcd_inverse(bool on) {
    const uint8_t cmd = on ? 0xA7 : 0xA6;
    lcd_command(&cmd, 1);
}

static void lcd_page(const GrayDisplay* d, int page) {
    const uint8_t cmd[] = {0x10 | (d->x0 >> 4), d->x0 & 15, 0xB0 | page};
    lcd_begin();
    furi_hal_gpio_write(&gpio_display_di, false);
    furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, cmd, sizeof(cmd), 100);
    furi_hal_gpio_write(&gpio_display_di, true);
    furi_hal_spi_bus_trx_dma(
        &furi_hal_spi_bus_handle_display,
        canvas_get_buffer(d->canvas) + page * 128,
        NULL,
        128,
        100);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_display);
}

static int32_t display_thread(void* context) {
    GrayDisplay* d = context;
    d->thread_id = furi_thread_get_current_id();
    timer_start(d);
    FURI_LOG_I(TAG, "time: %s", d->timer ? "TIM17" : "ticks");
    uint32_t start = time_us(d),
             rest = 0; // the scan at its first line, and a part of a microsecond
    uint32_t window = start, shown = 0, build = 0, commit = 0;
    Tiles tiles;
    TileLevel levels[MAX_LEVELS];
    for(uint32_t n = 0; !d->stop; n++) {
        furi_mutex_acquire(d->mutex, FuriWaitForever);
        memcpy(levels, d->levels, sizeof(levels));
        const uint32_t rate = d->config.rate1000, restart_us = MAX(d->config.restart_us, 0);
#if defined FZ_RAM_BUILD
        if(d->still)
            tiles_still(tiles, GRAY_SYNC_LEVELS);
        else
#endif
            tiles_by_phase(tiles, levels, GRAY_SYNC_LEVELS + 1, n);
        start += d->shift;
        d->shift = 0;
        furi_mutex_release(d->mutex);
        const uint32_t length = 1000000000U / rate,
                       line2 = length / (2 * SCAN_LINES); // (half a line)
        const bool stripe = d->stripe;

        if(d->restart) {
            // power save stops the LCD's oscillator: the scan begins anew
            d->restart = false;
            const uint8_t down[] = {0xA6, 0xAE, 0xA5}, wake[] = {0xA4, 0xAF};
            lcd_command(down, sizeof(down));
            furi_delay_ms(60);
            lcd_command(wake, sizeof(wake));
            const uint32_t woke = time_us(d);
            start = woke + restart_us;
            wait_until(d, woke + 250000, false); // (its supply comes back)
        }
        const uint32_t first = (stripe ? 56 : PAGE_HALF_LINES(0)) * line2;
        do {
            start += length;
            rest += 1000000000U % rate;
            if(rest >= rate) rest -= rate, start++;
            // behind (the restart, a flash write): whole frames on, in phase
        } while((int32_t)(start + first - time_us(d)) < 0);

        const uint32_t t0 = time_us(d);
        // (this thread goes before the game's: no swap comes in the middle)
        planes_render(
            (uint32_t*)canvas_get_buffer(d->canvas), d->frame, tiles, levels, GRAY_SYNC_LEVELS + 1);
        furi_mutex_acquire(d->mutex, FuriWaitForever);
        if(d->overlay) d->overlay(d->canvas, d->overlay_context);
        furi_mutex_release(d->mutex);
        build += time_us(d) - t0;

        if(stripe) {
            // "inverse" acts on the lines scanned from then on: a stripe where
            // the scan is, about the middle of the screen when in phase
            wait_until(d, start + 56 * line2, true);
            lcd_inverse(true);
            wait_until(d, start + 72 * line2, true);
            lcd_inverse(false);
        }
        for(int page = 0; page < 8; page++) {
            const uint32_t at = start + PAGE_HALF_LINES(page) * line2;
            // (with the stripe the picture stands still: at once, the last page
            // at its time would be too late for the next stripe)
            if(!stripe) wait_until(d, at, false);
            const uint32_t from = time_us(d);
            lcd_page(d, page);
            const uint32_t done = time_us(d), late = done - at;
            commit += done - from;
            if((int32_t)late > LATE_US) d->late_count++;
            if((int32_t)late > (int32_t)d->late_worst_us) d->late_worst_us = late;
        }
        shown++;

        const uint32_t elapsed = time_us(d) - window;
        if(elapsed >= 1000000) {
            d->actual_rate = shown * 1000000U / elapsed; // (shown: under 100)
            d->build_us = build / shown;
            d->commit_us = commit / shown;
            d->spin_us = d->spin / shown;
            shown = build = commit = d->spin = 0;
            window += elapsed;
        }
    }
    timer_stop(d);
    return 0;
}

GrayDisplay* gray_display_start(Gui* gui, uint8_t* frame, GrayConfig config) {
    GrayDisplay* d = malloc(sizeof(GrayDisplay));
    memset(d, 0, sizeof(GrayDisplay));
    d->gui = gui;
    d->frame = frame;
    d->x0 = furi_hal_rtc_is_flag_set(FuriHalRtcFlagHandOrient) ? 4 : 0;
    d->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    d->canvas = gui_direct_draw_acquire(gui);
    d->config = config;
    for(int i = 0; i < MAX_LEVELS; i++)
        d->levels[i].n = 1; // white, until set_config
    furi_hal_power_insomnia_enter(); // (the deep sleep would stop the timer)
    d->thread = furi_thread_alloc_ex("GrayDisplay", 1536, display_thread, d);
    furi_thread_set_priority(d->thread, FuriThreadPriorityHigh);
    furi_thread_start(d->thread);
    return d;
}

void gray_display_stop(GrayDisplay* d) {
    d->stop = true;
    furi_thread_join(d->thread);
    furi_thread_free(d->thread);
    furi_hal_power_insomnia_exit();
    gui_direct_draw_release(d->gui);
    furi_mutex_free(d->mutex);
    free(d);
}

void gray_display_set_config(GrayDisplay* d, GrayConfig config, const struct GrayLevel* levels) {
    furi_mutex_acquire(d->mutex, FuriWaitForever);
    d->config = config;
    for(int i = 0; i < MAX_LEVELS; i++)
        d->levels[i] = (TileLevel){levels[i].k, levels[i].n};
    furi_mutex_release(d->mutex);
}

void gray_display_set_overlay(GrayDisplay* d, GrayOverlay overlay, void* context) {
    furi_mutex_acquire(d->mutex, FuriWaitForever);
    d->overlay = overlay;
    d->overlay_context = context;
    furi_mutex_release(d->mutex);
}

void gray_display_set_stripe(GrayDisplay* d, bool on) {
    d->stripe = on;
}

void gray_display_restart(GrayDisplay* d) {
    d->restart = true;
}

void gray_display_shift(GrayDisplay* d, int32_t us) {
    furi_mutex_acquire(d->mutex, FuriWaitForever);
    d->shift += us;
    furi_mutex_release(d->mutex);
}

#if defined FZ_RAM_BUILD
void gray_display_toggle_still(GrayDisplay* d) {
    d->still = !d->still;
}
#endif

uint16_t gray_display_actual_rate(GrayDisplay* d) {
    return d->actual_rate;
}

void gray_display_lateness(GrayDisplay* d, uint32_t* worst_us, uint32_t* over) {
    *worst_us = d->late_worst_us;
    *over = d->late_count;
}

void gray_display_lateness_reset(GrayDisplay* d) {
    d->late_worst_us = 0;
    d->late_count = 0;
}

void gray_display_costs(GrayDisplay* d, uint32_t* build_us, uint32_t* commit_us, uint32_t* spin_us) {
    *build_us = d->build_us;
    *commit_us = d->commit_us;
    *spin_us = d->spin_us;
}
