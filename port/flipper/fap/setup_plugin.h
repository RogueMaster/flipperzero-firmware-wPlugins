// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: what the full version does before the game, as a plugin of
// the app: the screen calibration, the engine's check and its install into
// flash, the search for the WAD's sectors, the splash. Loaded before the
// engine takes its memory and gone when it does, so none of its ~10 KB is
// held in play.
#pragma once

#include <furi.h>
#include <storage/storage.h>

#include "../fz_api.h"
#include "gray_display.h"
#include "rawsd.h"

typedef struct
{
	// the app's: the plugin calls it through these
	void (*set_config)(GrayDisplay* display, GrayConfig config);
	void (*set_overlay)(GrayDisplay* display, GrayOverlay overlay, void* context);
	void (*set_stripe)(GrayDisplay* display, bool on);
	void (*shift)(GrayDisplay* display, int32_t us);
	void (*restart)(GrayDisplay* display);
	void (*build_lut)(uint8_t lut[64], const GrayConfig* config);
	void (*trace)(const char* fmt, ...);

	Storage* storage;
	GrayDisplay* display;
	uint8_t* frame;
	FuriMessageQueue* input;
	const char* splash;  // left on the screen at the end
	bool engine;         // check and install the engine, find the WAD's sectors
	bool calibrate;      // the screen calibration (the last)
	bool raw_reads;      // look for the sectors

	// and what it leaves
	GrayConfig gray;
	fz_image_header_t hdr;
	uint16_t pin_count; // the WAD's pages in flash
	RawMap raw;
} Setup;

typedef struct
{
	bool (*run)(Setup* setup); // false: no game (said on the screen)
} SetupPluginApi;

#define SETUP_PLUGIN_APPID "real_doom_full_setup"
#define SETUP_PLUGIN_API   1
#define SETUP_PLUGIN_PATH  APP_ASSETS_PATH("plugins/real_doom_full_setup.fal")

#define ENGINE_FILE APP_ASSETS_PATH("engine.bin")
