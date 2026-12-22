// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the RAM build's screen calibration as a plugin
// (calibration.h): loaded only to tune the screen, before the game takes the
// memory, so the app holds none of it in play.
#include <flipper_application/flipper_application.h>

#define CALIB_IN_PLUGIN
#include "calibration.c"
#include "fzwad.c" // (the logo's lump)

static const CalibrationPluginApi api = {.run = calibration_run_hosted, .start = start_screen_hosted};

static const FlipperAppPluginDescriptor descriptor = {
	.appid = CALIB_PLUGIN_APPID,
	.ep_api_version = CALIB_PLUGIN_API,
	.entry_point = &api,
};

const FlipperAppPluginDescriptor* real_doom_calib_ep(void)
{
	return &descriptor;
}
