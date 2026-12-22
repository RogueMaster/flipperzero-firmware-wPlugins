// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the full version's saved calibration read back (the app's part;
// the calibration itself is in the setup plugin, setup_plugin.c)
#include "calibration.h"

#define LAB_FILE EXT_PATH("apps_data/graylab/lcd.conf") // Gray Lab's: the same first four

static bool lcd_conf_read(Storage* storage, const char* path, GrayConfig* config)
{
	char text[96] = {0};
	File* f = storage_file_alloc(storage);
	if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) storage_file_read(f, text, sizeof(text) - 1);
	storage_file_free(f);
	int rate, restart, rise, fall, gamma = 100;
	if(sscanf(text, "rate1000=%d restart_us=%d rise_us=%d fall_us=%d gamma=%d", &rate, &restart, &rise, &fall, &gamma) < 4 ||
	   rate < 50000 || rate > 120000 || restart < 0 || rise < 5000 || fall < 5000 || gamma < 20 || gamma > 400)
		return false;
	*config = (GrayConfig){
		.rate1000 = rate,
		.period = GRAY_SYNC_LEVELS,
		.gamma = gamma / 100.0f,
		.restart_us = restart,
		.rise = rise / 1000.0f,
		.fall = fall / 1000.0f,
	};
	return true;
}

bool gray_config_load(Storage* storage, GrayConfig* config)
{
	return lcd_conf_read(storage, LCD_FILE, config) || lcd_conf_read(storage, LAB_FILE, config);
}
