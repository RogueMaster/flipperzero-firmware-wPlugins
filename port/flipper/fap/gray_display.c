// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: gray levels on the Flipper's 1-bit LCD.
 *
 * The STN panel is slow, so a pixel that blinks fast looks gray. A level L of
 * P is shown by lighting the pixel in L of every P subframes, using the
 * zephray.me technique: the L pulses are spread evenly over the period
 * (50% = on/off/on/off rather than on/on/off/off) and each pixel of a 4x4
 * block starts at a different phase, so neighbours do not blink together and
 * the flicker turns into fine, barely visible grain.
 *
 * A thread of its own builds every subframe from the frame (a darkness level a
 * pixel, up to 64 levels) and pushes it
 * to the panel at the calibrated rate, independently of how fast Doom renders.
 * The ST7567 refreshes the panel from its RAM at its own oscillator's frame
 * rate (70-80 Hz, no way to set or sync it). Unless the subframe rate matches
 * it closely, rows get some subframes twice and miss others, and the grays
 * slowly pulse; hence the 0.01 Hz calibration and the cycle-exact pacing.
 */

#include <furi.h>
#include <furi_hal.h>
#include <stm32wbxx_ll_spi.h>
#include <stm32wbxx_ll_tim.h>

#include "../../platform/fz_graymap.h"
#include "gray_display.h"

#define TAG "GrayDisplay"

static const uint8_t bayer4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

struct GrayDisplay
{
	Gui* gui;
	Canvas* canvas;
	FuriThread* thread;
	FuriMutex* mutex; // guards config and overlay
	uint8_t* frame;
	GrayConfig config;
	GrayOverlay overlay;
	void* overlay_context;
	volatile bool stop;
	FuriThreadId thread_id; // the display thread, for the wake timer's interrupt
	uint32_t wake_ticks_2ms; // the wake timer's ticks in 2 ms of the cycle counter
#if defined FZ_RAM_BUILD
	volatile bool still; // screenshot mode (gray_display_toggle_still)
#endif
	volatile uint16_t actual_rate;
	volatile uint32_t build_us, commit_us, spin_us; // averages over the last second
	volatile uint32_t late_worst_us, late_count;
	bool fast_layout; // canvas buffer is the usual u8g2 layout: 8-row pages of 128 bytes
};


void gray_frame_put(uint8_t* frame, int x, int y, uint8_t level)
{
	fz_frame_put(frame, x, y, level);
}


// on[row phase][column phase][level] = pixel is dark in subframe sf. Levels
// above the period (stale frame data after a calibration change) count as it;
// every writer keeps a pixel at or below FZ_GRAY_MAX_PERIOD.
#define LEVELS (FZ_GRAY_MAX_PERIOD + 1)
typedef uint8_t SubframeTable[4][4][LEVELS];

static void subframe_table(SubframeTable on, uint8_t period, uint8_t sf)
{
	// Each pixel of a 4x4 block starts at its own phase, its Bayer rank spread
	// over the period. For 16, 32 and 64 levels the offsets are bit-reversed:
	// plain multiples of period / 16 are all even at 32 and 64 levels, so a 50%
	// gray (on, off, on, off) blinked in step all over the screen, and a
	// repeated subframe (the LCD's rate is never quite ours) flashed it as a
	// band. Reversed, every pattern length gets its phases evenly: in any
	// subframe the dark pixels of a 4x4 block differ by at most one from the
	// next.
	int bits = 0;
	if(period == 16 || period == 32 || period == 64)
		for(int p = period; p > 1; p >>= 1) bits++;
	for(int k = 0; k < 16; k++) {
		int offset = bayer4[k] * period / 16;
		if(bits) {
			int reversed = 0;
			for(int b = 0; b < bits; b++) reversed |= ((offset >> b) & 1) << (bits - 1 - b);
			offset = reversed;
		}
		// a pulse in subframe t of level l when (t + 1) * l / period and
		// t * l / period differ, that is when t * l % period + l >= period:
		// t * l % period kept as a running sum, no divisions (1040 of them a
		// subframe were a sizable part of its build)
		const int t = (sf + offset) % period;
		uint8_t* cell = on[k >> 2][k & 3];
		int rest = 0; // t * level % period
		for(int level = 0; level <= period; level++) {
			cell[level] = rest + level >= period;
			rest += t;
			if(rest >= period) rest -= period;
		}
		for(int level = period + 1; level < LEVELS; level++) cell[level] = 1;
	}
}


#if defined FZ_GRAY_THRESHOLDS
// FZ_GRAY_THRESHOLDS (cdefines in application.fam, on): the subframe by one
// compare a pixel, four pixels an instruction, after rdefeo's "second"
// (github.com/rdefeo/second, src/display/dither.c, public domain): a pixel is
// dark in a subframe when its level reaches the threshold of its 4x4 phase.
// That takes pulses that stay lit as the level rises: the pulse order is the
// bit-reversed one (van der Corput), so the pulses of a level are spread, but
// less evenly than the table's (a gap up to about 1.5 times as long for some
// levels; same grays, same balance across the 4x4 block). On the device it
// looked better than the table, and it leaves the game more time; the table
// stays for a canvas of another layout.
// The phases: positions sf + bayer rank for 16..64 levels, so the 16 pixels
// of a block hold one each of 16 even slices of the order in every subframe
// (no screen-wide blink); the table's spread over the period below 16.
typedef uint8_t SubframeThresholds[4][4];

static void subframe_thresholds(SubframeThresholds thr, uint8_t period, uint8_t sf)
{
	static const uint8_t rank6[6] = {0, 3, 1, 4, 2, 5}; // as second's
	int bits = 0;
	if(!(period & (period - 1)))
		for(int p = period; p > 1; p >>= 1) bits++;
	for(int k = 0; k < 16; k++) {
		const int t = (sf + (period >= 16 ? bayer4[k] : bayer4[k] * period / 16)) % period;
		int rank = t;
		if(bits) {
			rank = 0;
			for(int b = 0; b < bits; b++) rank |= ((t >> b) & 1) << (bits - 1 - b);
		} else if(period == 6)
			rank = rank6[t];
		thr[k >> 2][k & 3] = rank + 1; // dark from level rank + 1
	}
}
#endif


// Find out whether the canvas buffer uses the plain u8g2 page layout.
static bool detect_layout(Canvas* canvas)
{
	static const struct { uint8_t x, y; } probes[] = {{5, 9}, {100, 50}, {127, 63}};
	uint8_t* buf = canvas_get_buffer(canvas);
	for(size_t i = 0; i < COUNT_OF(probes); i++) {
		canvas_clear(canvas);
		canvas_set_color(canvas, ColorBlack);
		canvas_draw_dot(canvas, probes[i].x, probes[i].y);
		int expect = (probes[i].y / 8) * 128 + probes[i].x;
		for(int j = 0; j < 1024; j++) {
			uint8_t want = j == expect ? 1 << (probes[i].y & 7) : 0;
			if(buf[j] != want) return false;
		}
	}
	return true;
}


// Hot: runs for every subframe (~75 times a second): a table lookup a pixel.
// A byte of the buffer is 8 pixels of a column (the ST7567's pages), made in
// one go from the column's 8 rows: a page starts at a row a multiple of 4, so
// row r uses the tables of row phase r & 3.
__attribute__((optimize("O2"))) static void render_subframe(GrayDisplay* d, SubframeTable on)
{
#if defined FZ_FRAME4
	// (the 4-bit frame by thresholds: gray_render.h; this a pixel at a time)
	if(d->fast_layout) {
		uint8_t* buf = canvas_get_buffer(d->canvas);
		for(int page = 0; page < 8; page++)
			for(int x = 0; x < 128; x++) {
				uint8_t bits = 0;
				for(int b = 0; b < 8; b++) bits |= on[b & 3][x & 3][fz_frame_get(d->frame, x, page * 8 + b)] << b;
				buf[page * 128 + x] = bits;
			}
	} else
#else
	if(d->fast_layout) {
		uint8_t* buf = canvas_get_buffer(d->canvas);
		for(int page = 0; page < 8; page++) {
			uint8_t* out = buf + page * 128;
			const uint8_t* rows = d->frame + page * 8 * 128;
			for(int x = 0; x < 128; x++) {
				const uint8_t* col = rows + x;
				const uint8_t* t0 = on[0][x & 3];
				const uint8_t* t1 = on[1][x & 3];
				const uint8_t* t2 = on[2][x & 3];
				const uint8_t* t3 = on[3][x & 3];
				// & 0x7f: the menu's pixels carry a mark (FZ_MENU_OVERLAY)
				out[x] = t0[col[0 * 128] & 0x7f] | t1[col[1 * 128] & 0x7f] << 1 | t2[col[2 * 128] & 0x7f] << 2 |
				         t3[col[3 * 128] & 0x7f] << 3 | t0[col[4 * 128] & 0x7f] << 4 | t1[col[5 * 128] & 0x7f] << 5 |
				         t2[col[6 * 128] & 0x7f] << 6 | t3[col[7 * 128] & 0x7f] << 7;
			}
		}
	} else
#endif
	{
		canvas_clear(d->canvas);
		canvas_set_color(d->canvas, ColorBlack);
		for(int y = 0; y < 64; y++)
			for(int x = 0; x < 128; x++)
				if(on[y & 3][x & 3][fz_frame_get(d->frame, x, y)]) canvas_draw_dot(d->canvas, x, y);
	}
}


#if defined FZ_GRAY_THRESHOLDS
#include <arm_acle.h>

#include "gray_render.h"

// The fast layout by Cortex-M4 SIMD (gray_render.h, after second's
// dither_subframe_pages). The frame and the canvas buffer are word aligned
// (malloc).
__attribute__((optimize("O2"))) static void render_thresholds(GrayDisplay* d, const SubframeThresholds thr)
{
	gray_render_thresholds(d->frame, (uint32_t*)canvas_get_buffer(d->canvas), thr);
}
#endif


#if defined FZ_LCD_DMA
// The canvas buffer to the ST7567 page by page, as u8g2's st756x driver sends
// it (column address, page address, 128 data bytes), but the data goes by DMA:
// the thread sleeps through the transfer and the CPU is left to the game.
// FZ_LCD_DMA (cdefines in application.fam) turns it on.
//
// The bus is held for the whole subframe: the SD card shares it, and a read
// slipping in between pages would show the lower pages late (the grays
// flicker); the SD card waits the ~2 ms instead. With the screen turned for
// left hands the firmware's driver starts at column 4 (u8g2's
// flipmode_x_offset), so this does too.
static void lcd_send_dma(uint8_t* buf)
{
	const uint8_t x = furi_hal_rtc_is_flag_set(FuriHalRtcFlagHandOrient) ? 4 : 0;
	furi_hal_spi_acquire(&furi_hal_spi_bus_handle_display);
	// The firmware drives the display at 4 MHz; the ST7567 takes SCLK pulses
	// down to 50 ns (10 MHz), so 8 MHz halves the time the shared bus is held.
	// acquire set the firmware's preset (and selected the display), the next
	// acquire (the SD card's) sets its own again. The display is deselected
	// while the SPI is off and on again: with CS high it drops any partial
	// byte, so a stray clock edge cannot shift the bits that follow.
	SPI_TypeDef* spi = furi_hal_spi_bus_handle_display.bus->spi;
	furi_hal_gpio_write(&gpio_display_cs, true);
	LL_SPI_Disable(spi);
	LL_SPI_SetBaudRatePrescaler(spi, LL_SPI_BAUDRATEPRESCALER_DIV8);
	LL_SPI_Enable(spi);
	furi_hal_gpio_write(&gpio_display_cs, false);
	for(uint8_t page = 0; page < 8; page++) {
		const uint8_t cmd[] = {0x10 | (x >> 4), 0x00 | (x & 15), 0xb0 | page};
		furi_hal_gpio_write(&gpio_display_di, false);
		furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, cmd, sizeof(cmd), 100);
		furi_hal_gpio_write(&gpio_display_di, true);
		furi_hal_spi_bus_trx_dma(&furi_hal_spi_bus_handle_display, buf + page * 128, NULL, 128, 100);
	}
	furi_hal_spi_release(&furi_hal_spi_bus_handle_display);
}
#endif


// The wake timer: TIM17 (the firmware uses it only for RFID and iButton),
// a microsecond a tick, wakes the display thread by its compare interrupt
// WAKE_EARLY_US before a subframe's deadline: the thread sleeps through the
// wait instead of spinning its last millisecond, and spins only the rest.
// Not there (TIM17 taken, or its clock not the CPU's): the ticks and the spin.
#define WAKE_TIMER    TIM17
#define WAKE_FLAG     1
#define WAKE_EARLY_US 30

static void wake_isr(void* context)
{
	GrayDisplay* d = context;
	if(LL_TIM_IsActiveFlag_CC1(WAKE_TIMER)) {
		LL_TIM_ClearFlag_CC1(WAKE_TIMER);
		LL_TIM_DisableIT_CC1(WAKE_TIMER);
		furi_thread_flags_set(d->thread_id, WAKE_FLAG);
	}
}

static bool wake_timer_start(GrayDisplay* d, uint32_t cpu_us)
{
	if(furi_hal_bus_is_enabled(FuriHalBusTIM17)) return false;
	furi_hal_bus_enable(FuriHalBusTIM17);
	LL_TIM_SetPrescaler(WAKE_TIMER, 64 - 1); // 64 MHz to 1 MHz
	LL_TIM_SetAutoReload(WAKE_TIMER, 0xFFFF);
	LL_TIM_GenerateEvent_UPDATE(WAKE_TIMER); // (the prescaler takes effect)
	LL_TIM_ClearFlag_UPDATE(WAKE_TIMER);
	LL_TIM_EnableCounter(WAKE_TIMER);
	// its clock against the cycle counter's: 2 ms
	const uint16_t c0 = LL_TIM_GetCounter(WAKE_TIMER);
	const uint32_t t0 = DWT->CYCCNT;
	while(DWT->CYCCNT - t0 < 2000 * cpu_us) {
	}
	const uint16_t ticks = LL_TIM_GetCounter(WAKE_TIMER) - c0;
	// (the same crystal on a device: 2000; an emulator's clocks may differ a
	// little, and the ticks are scaled by what was measured)
	if(ticks < 1900 || ticks > 2100) {
		FURI_LOG_W(TAG, "wake timer: %u ticks in 2 ms, not used", ticks);
		LL_TIM_DisableCounter(WAKE_TIMER);
		furi_hal_bus_disable(FuriHalBusTIM17);
		return false;
	}
	d->wake_ticks_2ms = ticks;
	furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1TrgComTim17, wake_isr, d);
	return true;
}

static void wake_timer_stop(void)
{
	LL_TIM_DisableIT_CC1(WAKE_TIMER);
	furi_hal_interrupt_set_isr(FuriHalInterruptIdTim1TrgComTim17, NULL, NULL);
	LL_TIM_DisableCounter(WAKE_TIMER);
	furi_hal_bus_disable(FuriHalBusTIM17);
}


static int32_t display_thread(void* context)
{
	GrayDisplay* d = context;
	const uint32_t cpu_us = furi_hal_cortex_instructions_per_microsecond();
	uint32_t next = DWT->CYCCNT, window = DWT->CYCCNT, shown = 0, build = 0, commit = 0, spin = 0;
	static SubframeTable on; // 1 KB
	d->thread_id = furi_thread_get_current_id();
	const bool wake = wake_timer_start(d, cpu_us);
	FURI_LOG_I(TAG, "pacing: %s", wake ? "wake timer" : "ticks and spin");

	while(!d->stop) {
		furi_mutex_acquire(d->mutex, FuriWaitForever);
		GrayConfig config = d->config;
		furi_mutex_release(d->mutex);

		// screenshot mode: subframe 0 every time, and with the thresholds a
		// still Bayer dither (no phase turning through the period)
#if defined FZ_RAM_BUILD
		const bool still = d->still;
#else
		const bool still = false;
#endif
		for(uint8_t sf = 0; sf < config.period && !d->stop; sf += still ? config.period : 1) {
			// build first, then send at the exact moment: the build time varies,
			// the moment the LCD gets the subframe must not
			uint32_t t0 = DWT->CYCCNT;
#if defined FZ_GRAY_THRESHOLDS
			if(d->fast_layout) {
				SubframeThresholds thr;
				if(still)
					for(int k = 0; k < 16; k++)
						thr[k >> 2][k & 3] = 1 + bayer4[k] * config.period / 16; // dark from this level
				else
					subframe_thresholds(thr, config.period, sf);
				render_thresholds(d, thr);
			} else
#endif
			{
				subframe_table(on, config.period, sf);
				render_subframe(d, on);
			}
			furi_mutex_acquire(d->mutex, FuriWaitForever);
			if(d->overlay) d->overlay(d->canvas, d->overlay_context);
			furi_mutex_release(d->mutex);
			build += DWT->CYCCNT - t0;

			// sleep a tick at a time (waking at the next 1 ms tick) while the
			// deadline is over a tick away, then spin (high priority: the spin
			// is time taken from the game, 0.1..1.1 ms; sleeping whole
			// milliseconds from mid-tick left 1..3)
			// cpu_us * 10^9 / rate1000 cycles, exactly, in 32 bits (no 64-bit
			// division from libgcc: 0.9 KB of the app's memory)
			next += cpu_us * (1000000000U / config.rate1000) + cpu_us * (1000000000U % config.rate1000) / config.rate1000;
			if((int32_t)(next - DWT->CYCCNT) / (int32_t)cpu_us < -50000)
				next = DWT->CYCCNT; // fell far behind: resync
			const int32_t left_us = (int32_t)(next - DWT->CYCCNT) / (int32_t)cpu_us;
			if(wake && left_us > WAKE_EARLY_US + 20) {
				furi_thread_flags_clear(WAKE_FLAG); // (a wake that came after a timeout)
				const uint32_t ticks = (uint32_t)(left_us - WAKE_EARLY_US) * d->wake_ticks_2ms / 2000;
				LL_TIM_OC_SetCompareCH1(WAKE_TIMER, (uint16_t)(LL_TIM_GetCounter(WAKE_TIMER) + ticks));
				LL_TIM_ClearFlag_CC1(WAKE_TIMER);
				LL_TIM_EnableIT_CC1(WAKE_TIMER);
				furi_thread_flags_wait(WAKE_FLAG, FuriFlagWaitAny, furi_ms_to_ticks(left_us / 1000 + 2));
				LL_TIM_DisableIT_CC1(WAKE_TIMER);
			} else
				while((int32_t)(next - DWT->CYCCNT) / (int32_t)cpu_us > 1100)
					furi_delay_tick(1);
			const uint32_t spin_from = DWT->CYCCNT;
			while((int32_t)(next - DWT->CYCCNT) > 0) {
			}
			spin += DWT->CYCCNT - spin_from;

			// a commit that starts late or takes long (SD holding the shared SPI
			// bus) shows the subframe at the wrong time
			uint32_t t1 = DWT->CYCCNT;
#if defined FZ_LCD_DMA
			if(d->fast_layout)
				lcd_send_dma(canvas_get_buffer(d->canvas));
			else
#endif
				canvas_commit(d->canvas);
			uint32_t took = DWT->CYCCNT - t1;
			commit += took;
			int32_t late_us = (int32_t)(t1 + took - next) / (int32_t)cpu_us - (int32_t)d->commit_us;
			if(d->commit_us && late_us > 1000) d->late_count++;
			if(d->commit_us && late_us > (int32_t)d->late_worst_us) d->late_worst_us = late_us;
			shown++;

			uint32_t elapsed = (DWT->CYCCNT - window) / cpu_us;
			if(elapsed >= 1000000) {
				d->actual_rate = shown * 1000000U / elapsed; // (shown: under 100)
				d->build_us = build / shown / cpu_us;
				d->commit_us = commit / shown / cpu_us;
				d->spin_us = spin / shown / cpu_us;
				shown = build = commit = spin = 0;
				window = DWT->CYCCNT;
			}
		}
	}
	if(wake) wake_timer_stop();
	return 0;
}


GrayDisplay* gray_display_start(Gui* gui, uint8_t* frame, GrayConfig config)
{
	GrayDisplay* d = malloc(sizeof(GrayDisplay));
	memset(d, 0, sizeof(GrayDisplay));
	d->gui = gui;
	d->frame = frame;
	d->config = config;
	d->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
	d->canvas = gui_direct_draw_acquire(gui);
	d->fast_layout = detect_layout(d->canvas);
	FURI_LOG_I(TAG, "canvas layout: %s", d->fast_layout ? "u8g2 pages" : "unknown, slow path");

	d->thread = furi_thread_alloc_ex("GrayDisplay", 1024, display_thread, d); // text overlays need it
	furi_thread_set_priority(d->thread, FuriThreadPriorityHigh);
	furi_thread_start(d->thread);
	return d;
}


void gray_display_stop(GrayDisplay* d)
{
	d->stop = true;
	furi_thread_join(d->thread);
	furi_thread_free(d->thread);
	gui_direct_draw_release(d->gui);
	furi_mutex_free(d->mutex);
	free(d);
}


void gray_display_set_config(GrayDisplay* d, GrayConfig config)
{
	furi_mutex_acquire(d->mutex, FuriWaitForever);
	d->config = config;
	furi_mutex_release(d->mutex);
}


#if defined FZ_RAM_BUILD
void gray_display_toggle_still(GrayDisplay* d)
{
	d->still = !d->still;
}
#endif

void gray_display_set_overlay(GrayDisplay* d, GrayOverlay overlay, void* context)
{
	furi_mutex_acquire(d->mutex, FuriWaitForever);
	d->overlay = overlay;
	d->overlay_context = context;
	furi_mutex_release(d->mutex);
}


uint16_t gray_display_actual_rate(GrayDisplay* d)
{
	return d->actual_rate;
}


void gray_display_lateness(GrayDisplay* d, uint32_t* worst_us, uint32_t* over_1ms)
{
	*worst_us = d->late_worst_us;
	*over_1ms = d->late_count;
}


void gray_display_lateness_reset(GrayDisplay* d)
{
	d->late_worst_us = 0;
	d->late_count = 0;
}


void gray_display_costs(GrayDisplay* d, uint32_t* build_us, uint32_t* commit_us, uint32_t* spin_us)
{
	*build_us = d->build_us;
	*commit_us = d->commit_us;
	*spin_us = d->spin_us;
}
