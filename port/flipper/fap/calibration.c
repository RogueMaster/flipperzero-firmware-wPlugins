// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: per-device screen calibration.
 *
 * How a blinking pixel looks depends on the panel (batch, temperature,
 * contrast), so the player tunes three things once and they are saved to
 * display.conf:
 *   1. subframe rate: equal to the LCD's own frame rate (0.01 Hz steps), so the grays stand still
 *   2. number of levels: as many as stay distinguishable
 *   3. gamma: the tone gradient looks even
 */

#include <furi.h>
#include <input/input.h>

#include "../../platform/fz_graymap.h"
#include "calibration.h"
#include "fzwad.h"
#include "ui_res.h"
#if defined FZ_GRAY_SYNC
#include "../../graylab/graylab_core.h"
#endif

#define CONFIG_DIR  EXT_PATH("apps_data/flipper_doom")
#define CONFIG_FILE EXT_PATH("apps_data/flipper_doom/display.conf")
#define RATE_MIN    10000  // 10 Hz, in 0.001 Hz
#define RATE_MAX    300000 // 300 Hz

#if defined CALIB_IN_PLUGIN
// CALIB_IN_PLUGIN: this file built into the RAM build's calibration plugin
// (calib_plugin.c), so the app holds none of it in play. The display is the
// app's: its calls come through the host the app passes in.
static const CalibrationHost* host;
#define gray_display_set_config(display, config)            host->set_config(display, config)
#define gray_display_set_overlay(display, overlay, context) host->set_overlay(display, overlay, context)
#define gray_display_actual_rate(display)                   host->actual_rate(display)
#endif

#if !defined FZ_RAM_BUILD || defined CALIB_IN_PLUGIN // (the screen's own, below)
#if !defined FZ_GRAY_SYNC
// the levels offered (a 4-bit frame, FZ_FRAME4, holds up to 15)
#if FZ_GRAY_MAX_PERIOD >= 64
static const uint8_t periods[] = {3, 4, 6, 8, 16, 32, 64};
#else
static const uint8_t periods[] = {3, 4, 6, 8};
#endif
#endif
static const uint8_t bayer4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
#endif


#if !defined FZ_GRAY_SYNC // (its own: calib_sync.c)
bool gray_config_load(Storage* storage, GrayConfig* config)
{
	File* f = storage_file_alloc(storage);
	bool ok = false;
	if(storage_file_open(f, CONFIG_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
		char text[64] = {0};
		storage_file_read(f, text, sizeof(text) - 1);
		// rate1000= (0.001 Hz); rate100= (0.01 Hz) and rate10= are older files
		int rate = 0, period = 0, gamma100 = 0;
		if(sscanf(text, "rate1000=%d period=%d gamma=%d", &rate, &period, &gamma100) == 3)
			;
		else if(sscanf(text, "rate100=%d period=%d gamma=%d", &rate, &period, &gamma100) == 3)
			rate *= 10;
		else if(sscanf(text, "rate10=%d period=%d gamma=%d", &rate, &period, &gamma100) == 3)
			rate *= 100;
		if(rate >= RATE_MIN && rate <= RATE_MAX && period >= 2 && period <= FZ_GRAY_CALIBRATED_MAX && gamma100 >= 20 &&
		   gamma100 <= 400) {
			config->rate1000 = rate;
			// a 4-bit frame (FZ_FRAME4) holds up to 15 levels: 8 then, the
			// calibrated rate and gamma kept
			config->period = period <= FZ_GRAY_MAX_PERIOD ? period : 8;
			config->gamma = gamma100 / 100.0f;
			ok = true;
		}
	}
	storage_file_free(f);
	return ok;
}


void gray_config_save(Storage* storage, const GrayConfig* config)
{
	storage_simply_mkdir(storage, CONFIG_DIR);
	File* f = storage_file_alloc(storage);
	if(storage_file_open(f, CONFIG_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
		char text[64];
		int n = snprintf(text, sizeof(text), "rate1000=%lu period=%d gamma=%d\n", config->rate1000, config->period,
		                 (int)(config->gamma * 100 + 0.5f));
		storage_file_write(f, text, n);
	}
	storage_file_free(f);
}

#endif

// The RAM build (fap_ram) has the calibration screen in a plugin of its own
// (CALIB_IN_PLUGIN), loaded only for it: not in the app itself.
#if !defined FZ_RAM_BUILD || defined CALIB_IN_PLUGIN

// The test screen: the Doom logo at the left as the game shows its grays with
// these settings, a strip under it (the tone gradient, or the raw levels as
// bars), and at the right the step's controls (the overlay).
#define PICTURE_W 72
#define LOGO_Y    3
#define LOGO_H    (UI_LOGO_BIG_H * PICTURE_W / UI_LOGO_BIG_W)
#define STRIP_Y   (LOGO_Y + LOGO_H + 3)
#define PANEL_X   (PICTURE_W + 2)

typedef struct
{
	uint8_t lut[64];
	uint8_t scale, period;
} Tone;

// a brightness 0..63 at (x, y), dithered as the game does
static void put_lum(uint8_t* frame, const Tone* t, int x, int y, int lum)
{
	uint8_t level = fz_level(t->lut[lum], t->scale, bayer4[y & 3][x & 3]);
	fz_frame_put(frame, x, y, level > t->period ? t->period : level);
}

// FZUI's bytes (ui_res.h). The app's own reader where there is one: from the
// menu the game has FZDOOM.WAD open, and opening it again waits forever for
// it to close. The plugin runs before the game, with the file closed.
#if defined CALIB_IN_PLUGIN
bool ui_res_read(Storage* storage, uint32_t pos, void* dest, uint16_t bytes)
{
	static uint32_t fzui; // (0: not found yet)
	uint16_t size;
	if(!fzui && (!fzwad_find(storage, "FZUI", &fzui, &size) || size != UI_RES_SIZE)) {
		fzui = 0;
		return false;
	}
	File* f = storage_file_alloc(storage);
	const bool ok = storage_file_open(f, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
	                storage_file_seek(f, fzui + pos, true) && storage_file_read(f, dest, bytes) == bytes;
	storage_file_free(f);
	return ok;
}
#endif

// the big logo (4 bits a pixel, 0 transparent, 1..15 brightness), scaled
// down: each pixel the mean of those it covers
#define LOGO_ROW  ((UI_LOGO_BIG_W + 1) / 2)
#define LOGO_READ 10 // rows a read
static void draw_logo(uint8_t* frame, const Tone* t, Storage* storage)
{
	uint8_t rows[LOGO_READ][LOGO_ROW];
	uint16_t sum[PICTURE_W] = {0};
	uint8_t count[PICTURE_W] = {0};
	for(int sy = 0; sy < UI_LOGO_BIG_H; sy++) {
		if(sy % LOGO_READ == 0 && !ui_res_read(storage, UI_LOGO_BIG_POS + sy * LOGO_ROW, rows, sizeof(rows))) return;
		const uint8_t* row = rows[sy % LOGO_READ];
		for(int sx = 0; sx < UI_LOGO_BIG_W; sx++) {
			const int n = (row[sx >> 1] >> ((sx & 1) * 4)) & 15;
			const int x = sx * PICTURE_W / UI_LOGO_BIG_W;
			sum[x] += n ? (n - 1) * 63 / 14 : 63; // (on white)
			count[x]++;
		}
		const int y = sy * LOGO_H / UI_LOGO_BIG_H;
		if(sy + 1 < UI_LOGO_BIG_H && (sy + 1) * LOGO_H / UI_LOGO_BIG_H == y) continue;
		for(int x = 0; x < PICTURE_W; x++) put_lum(frame, t, x, LOGO_Y + y, sum[x] / count[x]);
		memset(sum, 0, sizeof(sum));
		memset(count, 0, sizeof(count));
	}
}
typedef char assertLogoRows[UI_LOGO_BIG_H % LOGO_READ == 0 ? 1 : -1];

void calibration_picture(uint8_t* frame, const GrayConfig* config, int step, Storage* storage)
{
	Tone t;
	gray_build_lut(t.lut, config);
	t.scale = fz_lut_scale(config->period);
	t.period = config->period;
	memset(frame, 0, GRAY_FRAME_SIZE);
	draw_logo(frame, &t, storage);
	for(int y = STRIP_Y; y < 64; y++)
		for(int x = 0; x < PICTURE_W; x++) {
			if(step == 1) // the levels as they are, no gamma: can each be told apart?
				fz_frame_put(frame, x, y, x * (config->period + 1) / PICTURE_W);
			else // the game's tones, white to black: an even fade?
				put_lum(frame, &t, x, y, 63 - x * 63 / (PICTURE_W - 1));
		}
}


#if defined FZ_GRAY_SYNC
#include "calib_sync.c"
#else
typedef struct
{
	GrayDisplay* display;
	int step;
	GrayConfig config;
	char lines[5][16];
} Calibration;


static void overlay(Canvas* canvas, void* context)
{
	Calibration* c = context;
	canvas_set_color(canvas, ColorBlack);
	canvas_set_font(canvas, FontSecondary);
	for(int i = 0; i < 5; i++) canvas_draw_str(canvas, PANEL_X, 12 + i * 11, c->lines[i]);
}


static void update_lines(Calibration* c)
{
	char(*l)[16] = c->lines;
	switch(c->step) {
	case 0:
		strcpy(l[0], "1/3 Rate");
		snprintf(l[1], sizeof(l[1]), "%lu.%03luHz", c->config.rate1000 / 1000, c->config.rate1000 % 1000);
		strcpy(l[2], "<> 0.001");
		strcpy(l[3], "^v 0.01");
		strcpy(l[4], "OK: next");
		break;
	case 1:
		strcpy(l[0], "2/3 Grays");
		snprintf(l[1], sizeof(l[1]), "%d levels", c->config.period + 1);
		strcpy(l[2], "<> change");
		strcpy(l[3], "OK: next");
		strcpy(l[4], "Back: prev");
		break;
	default:
		strcpy(l[0], "3/3 Gamma");
		snprintf(l[1], sizeof(l[1]), "%d.%02d", (int)c->config.gamma, (int)(c->config.gamma * 100 + 0.5f) % 100);
		strcpy(l[2], "<> 0.1");
		strcpy(l[3], "OK: save");
		strcpy(l[4], "Back: prev");
		break;
	}
}


bool calibration_run(GrayDisplay* display, uint8_t* frame, GrayConfig* config, FuriMessageQueue* input, Storage* storage)
{
	Calibration c = {.display = display, .step = 0, .config = *config};
	gray_display_set_config(display, c.config);
	calibration_picture(frame, &c.config, 0, storage);
	update_lines(&c);
	gray_display_set_overlay(display, overlay, &c);

	bool done = false, cancelled = false;
	while(!done && !cancelled) {
		InputEvent e;
		if(furi_message_queue_get(input, &e, FuriWaitForever) != FuriStatusOk) continue;
		// on the press, as the menu: the release of the OK that opened the
		// calibration from the menu must not count as a step
		if(e.type != InputTypePress && e.type != InputTypeRepeat) continue;
		if(e.type == InputTypeRepeat && (e.key == InputKeyOk || e.key == InputKeyBack)) continue;

		int dir = e.key == InputKeyRight ? 1 : e.key == InputKeyLeft ? -1 : 0;
		const int step_before = c.step;
		const GrayConfig before = c.config;
		if(c.step == 0) {
			// left/right 0.001 Hz, up/down 0.01 Hz; held, ten times that
			if(e.key == InputKeyUp) dir = 10;
			if(e.key == InputKeyDown) dir = -10;
			if(e.type == InputTypeRepeat) dir *= 10;
			c.config.rate1000 = CLAMP((int32_t)c.config.rate1000 + dir, RATE_MAX, RATE_MIN);
		} else if(c.step == 1 && dir) {
			size_t i = 0;
			while(i < COUNT_OF(periods) && periods[i] != c.config.period) i++;
			i = (i + COUNT_OF(periods) + dir) % COUNT_OF(periods);
			c.config.period = periods[i];
		} else if(c.step == 2 && dir) {
			c.config.gamma = CLAMP(c.config.gamma + dir * 0.1f, 4.0f, 0.2f);
		}

		if(e.key == InputKeyOk) {
			if(++c.step == 3) done = true;
		}
		if(e.key == InputKeyBack) {
			if(c.step == 0)
				cancelled = true;
			else
				c.step--;
		}
		if(done || cancelled) break;

		gray_display_set_config(display, c.config);
		// a new picture only when what it shows changed (the rate does not
		// change it, and the SD reads take a moment)
		if(c.config.period != before.period || c.config.gamma != before.gamma || (c.step == 1) != (step_before == 1))
			calibration_picture(frame, &c.config, c.step, storage);
		update_lines(&c);
	}

	gray_display_set_overlay(display, NULL, NULL);
	if(done) {
		*config = c.config;
		gray_config_save(storage, config);
	}
	gray_display_set_config(display, *config);
	return done;
}
#endif // FZ_GRAY_SYNC
#endif // !FZ_RAM_BUILD || CALIB_IN_PLUGIN

#if defined CALIB_IN_PLUGIN
static bool calibration_run_hosted(const CalibrationHost* display_host, GrayDisplay* display, uint8_t* frame,
                                   GrayConfig* config, FuriMessageQueue* input, Storage* storage)
{
	host = display_host;
	return calibration_run(display, frame, config, input, storage);
}


// The start screen (DOOM RAM): what each button does, drawn over a blank frame.
#include <gui/elements.h>

// an arrow 7 wide, 4 deep, its tip at (x, y): dir 0 up, 1 down, 2 left, 3 right
static void arrow(Canvas* canvas, int x, int y, int dir)
{
	for(int i = 0; i < 4; i++) {
		if(dir == 0) canvas_draw_line(canvas, x - i, y + i, x + i, y + i);
		if(dir == 1) canvas_draw_line(canvas, x - i, y - i, x + i, y - i);
		if(dir == 2) canvas_draw_line(canvas, x + i, y - i, x + i, y + i);
		if(dir == 3) canvas_draw_line(canvas, x - i, y - i, x - i, y + i);
	}
}

// a label at the right, a line to it from (x, y) on the pad
#define LABEL_X 54
static void label(Canvas* canvas, int x, int y, int row_y, const char* text)
{
	canvas_draw_line(canvas, x, y, LABEL_X - 3, row_y);
	canvas_draw_dot(canvas, x, y);
	canvas_draw_str(canvas, LABEL_X, row_y + 3, text);
}

// The Flipper's buttons as they are: the pad with OK in the middle, Back
// below at its right; a line from each to what it does in the game.
static void start_overlay(Canvas* canvas, void* context)
{
	UNUSED(context);
	enum { CX = 18, CY = 24, R = 17, BX = 41, BY = 45 };
	canvas_set_color(canvas, ColorBlack);
	canvas_set_font(canvas, FontSecondary);

	canvas_draw_circle(canvas, CX, CY, R); // the pad
	canvas_draw_circle(canvas, CX, CY, 7); // OK
	canvas_draw_str_aligned(canvas, CX + 1, CY, AlignCenter, AlignCenter, "OK");
	arrow(canvas, CX, CY - R + 3, 0);
	arrow(canvas, CX, CY + R - 3, 1);
	arrow(canvas, CX - R + 3, CY, 2);
	arrow(canvas, CX + R - 3, CY, 3);

	canvas_draw_circle(canvas, BX, BY, 6); // Back: a return arrow
	canvas_draw_line(canvas, BX - 2, BY, BX - 2, BY + 2);
	canvas_draw_dot(canvas, BX - 3, BY + 1);
	canvas_draw_line(canvas, BX - 2, BY + 1, BX + 2, BY + 1);
	canvas_draw_line(canvas, BX + 2, BY + 1, BX + 2, BY - 2);
	canvas_draw_line(canvas, BX + 2, BY - 2, BX - 1, BY - 2);

	label(canvas, CX + 4, CY - R + 4, 6, "forward");
	label(canvas, CX + 5, CY - 6, 14, "fire");
	label(canvas, CX + R - 2, CY, 22, "turn");
	label(canvas, CX + 4, CY + R - 4, 30, "backward");
	label(canvas, BX + 6, BY - 3, 38, "use, hold: quit");
	label(canvas, BX + 6, BY + 1, 46, "x2: screenshot");

	elements_button_left(canvas, "Screen");
	elements_button_center(canvas, "Play");
}

static bool start_screen_hosted(const CalibrationHost* display_host, GrayDisplay* display, uint8_t* frame,
                                GrayConfig* config, FuriMessageQueue* input, Storage* storage, bool calibrated)
{
	host = display_host;
	if(!calibrated) calibration_run(display, frame, config, input, storage);
	while(true) {
		memset(frame, 0, FZ_GRAY_BYTES);
		gray_display_set_overlay(display, start_overlay, NULL);
		furi_message_queue_reset(input);
		// a press begun here only: the release of the Back that left the
		// calibration (it acts on the press) must not leave the app
		InputEvent e;
		InputKey pressed = InputKeyMAX;
		while(true) {
			furi_check(furi_message_queue_get(input, &e, FuriWaitForever) == FuriStatusOk);
			if(e.type == InputTypePress) pressed = e.key;
			if(e.type == InputTypeShort && e.key == pressed &&
			   (e.key == InputKeyOk || e.key == InputKeyLeft || e.key == InputKeyBack))
				break;
		}
		gray_display_set_overlay(display, NULL, NULL);
		if(e.key != InputKeyLeft) return e.key == InputKeyOk;
		calibration_run(display, frame, config, input, storage);
	}
}
#endif
