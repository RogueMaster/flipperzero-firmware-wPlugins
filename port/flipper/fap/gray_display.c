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
	volatile uint16_t actual_rate;
	volatile uint32_t build_us, commit_us; // averages over the last second
	volatile uint32_t late_worst_us, late_count;
	bool fast_layout; // canvas buffer is the usual u8g2 layout: 8-row pages of 128 bytes
	uint8_t lcd_rate_set; // the frame rate sent to the LCD (0: its default)
};


void gray_frame_put(uint8_t* frame, int x, int y, uint8_t level)
{
	frame[y * 128 + x] = level;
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
		int t0 = sf + offset;
		for(int level = 0; level < LEVELS; level++) {
			int l = level > period ? period : level;
			int t = t0 % period;
			on[k >> 2][k & 3][level] = (t + 1) * l / period != t * l / period;
		}
	}
}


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
__attribute__((optimize("O2"))) static void render_subframe(GrayDisplay* d, SubframeTable on)
{
	if(d->fast_layout) {
		uint8_t* buf = canvas_get_buffer(d->canvas);
		for(int page = 0; page < 8; page++) {
			uint8_t* out = buf + page * 128;
			memset(out, 0, 128);
			for(int r = 0; r < 8; r++) {
				const int y = page * 8 + r;
				const uint8_t* row = d->frame + y * 128;
				const uint8_t* p0 = on[y & 3][0];
				const uint8_t* p1 = on[y & 3][1];
				const uint8_t* p2 = on[y & 3][2];
				const uint8_t* p3 = on[y & 3][3];
				for(int x = 0; x < 128; x += 4) {
					out[x] |= p0[row[x]] << r;
					out[x + 1] |= p1[row[x + 1]] << r;
					out[x + 2] |= p2[row[x + 2]] << r;
					out[x + 3] |= p3[row[x + 3]] << r;
				}
			}
		}
	} else {
		canvas_clear(d->canvas);
		canvas_set_color(d->canvas, ColorBlack);
		for(int y = 0; y < 64; y++)
			for(int x = 0; x < 128; x++)
				if(on[y & 3][x & 3][d->frame[y * 128 + x]]) canvas_draw_dot(d->canvas, x, y);
	}
}


const uint16_t gray_lcd_rates[GRAY_LCD_RATES] = {75, 110, 150, 190};

// ST7567A display setting mode: enter, duty 1/65, bias 1/9 (the firmware's),
// frame rate FR, leave; then display start line 0 (on a plain ST7567 the
// enter and leave bytes set the start line instead).
static void lcd_set_frame_rate(uint8_t fr)
{
	const uint8_t cmd[] = {0x72, 0xd4, 0x90, (uint8_t)(0x98 | fr), 0x70, 0x40};
	furi_hal_spi_acquire(&furi_hal_spi_bus_handle_display);
	furi_hal_gpio_write(&gpio_display_di, false);
	furi_hal_spi_bus_tx(&furi_hal_spi_bus_handle_display, cmd, sizeof(cmd), 100);
	furi_hal_spi_release(&furi_hal_spi_bus_handle_display);
}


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


static int32_t display_thread(void* context)
{
	GrayDisplay* d = context;
	const uint32_t cpu_us = furi_hal_cortex_instructions_per_microsecond();
	uint32_t next = DWT->CYCCNT, window = DWT->CYCCNT, shown = 0, build = 0, commit = 0;
	static SubframeTable on; // 1 KB

	while(!d->stop) {
		furi_mutex_acquire(d->mutex, FuriWaitForever);
		GrayConfig config = d->config;
		furi_mutex_release(d->mutex);

		// the LCD's frame rate, when the calibration changed it (once)
		if(config.lcd_rate != d->lcd_rate_set && config.lcd_rate < GRAY_LCD_RATES) {
			lcd_set_frame_rate(config.lcd_rate);
			d->lcd_rate_set = config.lcd_rate;
		}

		for(uint8_t sf = 0; sf < config.period && !d->stop; sf++) {
			// build first, then send at the exact moment: the build time varies,
			// the moment the LCD gets the subframe must not
			uint32_t t0 = DWT->CYCCNT;
			subframe_table(on, config.period, sf);
			render_subframe(d, on);
			furi_mutex_acquire(d->mutex, FuriWaitForever);
			if(d->overlay) d->overlay(d->canvas, d->overlay_context);
			furi_mutex_release(d->mutex);
			build += DWT->CYCCNT - t0;

			// sleep until ~1 ms before the deadline, then spin (high priority,
			// so keep the spin short)
			next += (uint32_t)((uint64_t)cpu_us * 100000000U / config.rate100);
			int32_t wait_us = (int32_t)(next - DWT->CYCCNT) / (int32_t)cpu_us;
			if(wait_us > 1500)
				furi_delay_ms((wait_us - 1000) / 1000);
			else if(wait_us < -50000)
				next = DWT->CYCCNT; // fell far behind: resync
			while((int32_t)(next - DWT->CYCCNT) > 0) {
			}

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
				d->actual_rate = shown * 1000000ULL / elapsed;
				d->build_us = build / shown / cpu_us;
				d->commit_us = commit / shown / cpu_us;
				shown = build = commit = 0;
				window = DWT->CYCCNT;
			}
		}
	}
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
	if(d->lcd_rate_set) lcd_set_frame_rate(0); // back to 75 Hz for the firmware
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


void gray_display_costs(GrayDisplay* d, uint32_t* build_us, uint32_t* commit_us)
{
	*build_us = d->build_us;
	*commit_us = d->commit_us;
}
