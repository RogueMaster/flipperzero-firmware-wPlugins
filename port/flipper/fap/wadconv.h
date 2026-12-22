// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <gui/gui.h>
#include <storage/storage.h>

// FZDOOM.WAD is there and made by this converter, or it is made now from the
// player's doom1.wad (with a screen of its own); false if it cannot be
bool wadconv_ensure(Storage* storage, Gui* gui);

// the parts: whether FZDOOM.WAD is there and current (its FZVER lump), and
// making it (the screen, the converter)
bool wadconv_current(Storage* storage);
bool wadconv_make(Storage* storage, Gui* gui);

// The converter plugin (wadconv_plugin.c): wadconv_make, its
// screen and the converter in a plugin of the app, loaded only to make
// FZDOOM.WAD (wadconv_check.c), so none of it takes memory in play.
#if defined FZ_GRAY_SYNC // the full version's
#define WADCONV_PLUGIN_APPID "real_doom_full_conv"
#define WADCONV_PLUGIN_API   2 // (1: the converter alone)
#else
#define WADCONV_PLUGIN_APPID "real_doom_conv"
#define WADCONV_PLUGIN_API   1
#endif
#define WADCONV_PLUGIN_PATH  APP_ASSETS_PATH("plugins/" WADCONV_PLUGIN_APPID ".fal")

typedef struct
{
	bool (*make)(Storage* storage, Gui* gui);
} WadconvPluginApi;
