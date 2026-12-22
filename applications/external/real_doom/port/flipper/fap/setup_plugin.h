// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: what is done before the game, as a plugin of
// the app: the screen calibration, the engine's check and its install into
// flash (the full version), the controls and the end screen (the RAM one), the
// search for the WAD's sectors, the splash. Loaded before the
// engine takes its memory and gone when it does, so none of its ~10 KB is
// held in play.
#pragma once

#include <furi.h>
#include <storage/storage.h>

#include "../fz_api.h"
#include "gray_display.h"
#include "rawsd.h"

typedef struct {
    // the app's: the plugin calls it through these
    void (*set_config)(GrayDisplay* display, GrayConfig config, const struct GrayLevel* levels);
    void (*set_overlay)(GrayDisplay* display, GrayOverlay overlay, void* context);
    void (*set_stripe)(GrayDisplay* display, bool on);
    void (*shift)(GrayDisplay* display, int32_t us);
    void (*restart)(GrayDisplay* display);
    void (*trace)(const char* fmt, ...);

    Storage* storage;
    GrayDisplay* display;
    uint8_t* frame;
    FuriMessageQueue* input;
    const char* splash; // left on the screen at the end
    bool first; // the app's start: the engine, the calibration if there is none
    bool calibrate; // the screen calibration
    bool level_done; // the RAM version's end screen
    bool raw_reads; // look for the sectors

    // and what it leaves
    GrayConfig gray;
    uint8_t lum_to_level[64];
#if defined FZ_RAM_BUILD
    bool bt_was_on; // turned off for the game
#else
    fz_image_header_t hdr;
    uint16_t pin_count; // the WAD's pages in flash
#endif
    RawMap raw;
} Setup;

typedef struct {
    bool (*run)(Setup* setup); // false: no game (said on the screen)
} SetupPluginApi;

#if defined FZ_RAM_BUILD
#define SETUP_PLUGIN_APPID "real_doom_setup"
#else
#define SETUP_PLUGIN_APPID "real_doom_full_setup"
#define ENGINE_FILE        APP_ASSETS_PATH("engine.bin")
#endif
#define SETUP_PLUGIN_API  2
#define SETUP_PLUGIN_PATH APP_ASSETS_PATH("plugins/" SETUP_PLUGIN_APPID ".fal")
