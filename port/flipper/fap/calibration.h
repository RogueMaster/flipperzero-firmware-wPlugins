// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: per-device screen calibration for the gray display.
#pragma once

#include <furi.h>
#include <storage/storage.h>

#include "gray_display.h"

#if defined FZ_GRAY_SYNC
#define GRAY_CONFIG_DEFAULT \
	((GrayConfig){.rate1000 = 75000, .period = GRAY_SYNC_LEVELS, .gamma = 1.0f, .restart_us = -1, .rise = 60, .fall = 60})
#else
#define GRAY_CONFIG_DEFAULT ((GrayConfig){.rate1000 = 75000, .period = 4, .gamma = 1.0f}) // ST7567 typical 75 Hz
#endif

#define LCD_FILE EXT_PATH("apps_data/flipper_doom/lcd.conf") // the full version's

// false if there is no saved calibration (config is left untouched)
bool gray_config_load(Storage* storage, GrayConfig* config);
void gray_config_save(Storage* storage, const GrayConfig* config);

// Interactive, three steps: subframe rate, number of levels, gamma.
// Reads InputEvents from `input`; saves and returns true on completion,
// returns false (config restored) if the user backs out.
bool calibration_run(GrayDisplay* display, uint8_t* frame, GrayConfig* config, FuriMessageQueue* input, Storage* storage);

// The test screen of a step (0 rate, 1 levels, 2 gamma): the Doom logo, and
// a gradient or the levels as bars.
void calibration_picture(uint8_t* frame, const GrayConfig* config, int step, Storage* storage);

// The RAM build's calibration plugin (calib_plugin.c): calibration_run in a
// plugin of the app, loaded only for it. The display stays the app's: the
// plugin calls it through these.
typedef struct
{
	void (*set_config)(GrayDisplay* display, GrayConfig config);
	void (*set_overlay)(GrayDisplay* display, GrayOverlay overlay, void* context);
	uint16_t (*actual_rate)(GrayDisplay* display);
} CalibrationHost;

typedef struct
{
	bool (*run)(const CalibrationHost* host, GrayDisplay* display, uint8_t* frame, GrayConfig* config,
	            FuriMessageQueue* input, Storage* storage);
	// The start screen: the controls, OK plays (true), Left tunes the screen
	// (calibration_run, then the start screen again), Back leaves (false).
	// Without a saved calibration (calibrated false) the calibration first.
	bool (*start)(const CalibrationHost* host, GrayDisplay* display, uint8_t* frame, GrayConfig* config,
	              FuriMessageQueue* input, Storage* storage, bool calibrated);
} CalibrationPluginApi;

#define CALIB_PLUGIN_APPID "real_doom_calib"
#define CALIB_PLUGIN_API   3
#define CALIB_PLUGIN_PATH  APP_ASSETS_PATH("plugins/real_doom_calib.fal")
