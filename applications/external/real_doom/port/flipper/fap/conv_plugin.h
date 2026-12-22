// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the WAD converter (port/conv) as a plugin of the app, loaded
// only for a conversion: its code takes no RAM while the game runs.
#pragma once

#include "../../conv/fzconv.h"

#define CONV_PLUGIN_APPID "real_doom_full_conv"
#define CONV_PLUGIN_API   1
#define CONV_PLUGIN_PATH  APP_ASSETS_PATH("plugins/real_doom_full_conv.fal")

typedef struct {
    bool (*run)(const fzconv_io_t* io, uint8_t stages, char* error, uint16_t error_size);
} ConvPluginApi;
