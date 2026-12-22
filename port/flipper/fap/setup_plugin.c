// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the full version's setup plugin, see setup_plugin.h.
#include <flipper_application/flipper_application.h>
#include <furi_hal.h>

#include "setup_plugin.h"

static Setup* setup;

// the app's display and log, for the parts below
#define gray_display_set_config(display, config)            setup->set_config(display, config)
#define gray_display_set_overlay(display, overlay, context) setup->set_overlay(display, overlay, context)
#define gray_display_set_stripe(display, on)                setup->set_stripe(display, on)
#define gray_display_shift(display, us)                     setup->shift(display, us)
#define gray_display_restart(display)                       setup->restart(display)
#define gray_build_lut(lut, config)                         setup->build_lut(lut, config)
#define trace(...)                                          setup->trace(__VA_ARGS__)

#define UI_SCREENS
#define RAWSD_FIND
#include "fzwad.c"
#include "ui.c"
#undef SOLID
#include "calibration.c"
#undef TAG
#include "flash_install.c"
#undef PAGE_SIZE
#include "rawsd.c"

// exists while the engine is being written to flash: if the Flipper is reset
// meanwhile, the next start rewrites it without reading the flash first
#define INSTALL_MARKER EXT_PATH("apps_data/flipper_doom/installing")

// ---- text screens ----

static const char* lines[4];

static void text_overlay(Canvas* canvas, void* context)
{
	UNUSED(context);
	canvas_set_color(canvas, ColorBlack);
	for(int i = 0; i < 4; i++) {
		canvas_set_font(canvas, i ? FontSecondary : FontPrimary);
		canvas_draw_str(canvas, 2, 12 + i * 14, lines[i]);
	}
}

static void show_text(const char* l0, const char* l1, const char* l2, const char* l3)
{
	gray_display_set_overlay(setup->display, NULL, NULL); // (not while the lines change)
	lines[0] = l0, lines[1] = l1, lines[2] = l2, lines[3] = l3;
	memset(setup->frame, 0, GRAY_FRAME_SIZE);
	gray_display_set_overlay(setup->display, text_overlay, NULL);
}

static bool back_within(uint32_t ms)
{
	InputEvent e;
	while(furi_message_queue_get(setup->input, &e, ms) == FuriStatusOk)
		if(e.type == InputTypeShort && e.key == InputKeyBack) return true;
	return false;
}

static bool fail(const char* l0, const char* l1, const char* l2)
{
	show_text(l0, l1, l2, "Back: exit");
	furi_message_queue_reset(setup->input);
	while(!back_within(FuriWaitForever)) {
	}
	return false;
}

// The Doom logo on white, a status line and, with permille >= 0, a progress bar.
static void show_splash(const char* status, int permille)
{
	void* scratch = ui_res_loaded() ? malloc(UI_SCRATCH) : NULL;
	if(!scratch) {
		show_text("Doom", status, "", "");
		return;
	}
	gray_display_set_overlay(setup->display, NULL, NULL);
	Ui* ui = ui_open(scratch, setup->storage, &setup->gray);
	ui_clear(ui);
	ui_logo(ui, (128 - 123) / 2, 0);
	if(permille >= 0) {
		ui_text_center(ui, 49, status);
		ui_progress(ui, 14, 58, 100, permille);
	} else
		ui_text_center(ui, 56, status);
	// in grays; the engine's install (a progress) in black and white: the
	// flash writes stop the CPU and the late subframes would flicker
	ui_present(ui, setup->frame, permille >= 0);
	ui_close(ui);
	free(scratch);
}

// ---- the engine ----

static void install_progress(void* context, uint32_t done, uint32_t total)
{
	UNUSED(context);
	show_splash("INSTALLING ENGINE", total ? done * 1000 / total : 0);
}

static bool install(File* file, FlashWad* w)
{
	const char* error = NULL;
	if(!flash_gap_is_free(&error)) return fail("Cannot install", error, "Free flash may be in use");
	if(furi_hal_bt_is_active()) {
		show_text("Engine update", "Goes to flash once.", "Turn Bluetooth OFF,", "then come back here");
		while(furi_hal_bt_is_active())
			if(back_within(500)) return false;
	}
	File* marker = storage_file_alloc(setup->storage);
	storage_file_open(marker, INSTALL_MARKER, FSAM_WRITE, FSOM_CREATE_ALWAYS);
	storage_file_free(marker);
	const bool ok = flash_image_install(file, &setup->hdr, w, install_progress, NULL, &error);
	if(ok) storage_simply_remove(setup->storage, INSTALL_MARKER);
	trace("install %s", ok ? "ok, marker removed" : error);
	return ok || fail("Install failed", error, "");
}

// Make sure the engine in flash matches engine.bin with the WAD's light table
// and pages in it; install it if needed. Then where the WAD lies on the card.
static bool ensure_engine(File* file, FlashWad* w)
{
	if(!fzwad_read_lump(setup->storage, "FZLUM", w->lum, FZ_LUM_SIZE))
		return fail("Doom", "FZDOOM.WAD is missing", "or from an older version");
	if(!storage_file_open(file, ENGINE_FILE, FSAM_READ, FSOM_OPEN_EXISTING))
		return fail("Doom", "engine.bin is missing", "Reinstall the app");
	if(!flash_wad_open(file, setup->storage, w)) return fail("Doom", "FZDOOM.WAD is missing", "");
	ui_res_use_file(w->wad, NULL); // the splash's pictures through this file, the only one open

	const bool interrupted = storage_file_exists(setup->storage, INSTALL_MARKER);
	setup->pin_count = w->pin_count;
	trace("engine check, interrupted install: %d, %u WAD pages in flash", interrupted, w->pin_count);
	const FlashImageState state = flash_image_check(file, &setup->hdr, !interrupted, w);
	if(state == FlashImageBadFile) return fail("Doom", "engine.bin is damaged", "or for another version");
	if(state == FlashImageMissing && !install(file, w)) return false;
	trace("engine ready");

	setup->raw.size = 0;
	if(setup->raw_reads) {
		char why[48];
		const bool raw_ok = rawsd_find("/apps_data/flipper_doom/FZDOOM.WAD", w->wad, &setup->raw, why, sizeof(why));
		trace("WAD sector reads: %s (%s)", raw_ok ? "on" : "off", why);
	}
	return true;
}

static bool run(Setup* s)
{
	setup = s;
	ui_res_load(s->storage, FZWAD_PATH);
	if(s->engine) {
		show_splash("LOADING...", -1);
		File* file = storage_file_alloc(s->storage);
		FlashWad* w = malloc(sizeof(FlashWad));
		w->wad = storage_file_alloc(s->storage);
		const bool ok = ensure_engine(file, w);
		ui_res_use_file(NULL, NULL);
		storage_file_free(file);
		storage_file_free(w->wad);
		free(w);
		if(!ok) {
			gray_display_set_overlay(s->display, NULL, NULL); // (this code goes away)
			return false;
		}
	}
	if(s->calibrate) calibration_run(s->display, s->frame, &s->gray, s->input, s->storage);
	show_splash(s->splash, -1);
	if(!ui_res_loaded()) gray_display_set_overlay(s->display, NULL, NULL);
	return true;
}

static const SetupPluginApi api = {.run = run};

static const FlipperAppPluginDescriptor descriptor = {
	.appid = SETUP_PLUGIN_APPID,
	.ep_api_version = SETUP_PLUGIN_API,
	.entry_point = &api,
};

const FlipperAppPluginDescriptor* real_doom_full_setup_ep(void)
{
	return &descriptor;
}
