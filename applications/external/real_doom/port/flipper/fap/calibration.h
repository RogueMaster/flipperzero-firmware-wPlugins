// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: per-device screen calibration for the gray display.
#pragma once

#include <furi.h>
#include <storage/storage.h>

#include "gray_display.h"

#define GRAY_CONFIG_DEFAULT         \
    ((GrayConfig){                  \
        .rate1000 = 75000,          \
        .period = GRAY_SYNC_LEVELS, \
        .gamma = 1.0f,              \
        .restart_us = -1,           \
        .rise = 60,                 \
        .fall = 60})

#define LCD_FILE EXT_PATH("apps_data/flipper_doom/lcd.conf")

// Interactive, four steps (calib_sync.c). Reads InputEvents from `input`;
// saves and returns true on completion, returns false (config restored) if
// the user backs out.
bool calibration_run(
    GrayDisplay* display,
    uint8_t* frame,
    GrayConfig* config,
    FuriMessageQueue* input,
    Storage* storage);

// The test screen: the Doom logo and a gradient.
void calibration_picture(uint8_t* frame, const GrayConfig* config, Storage* storage);
