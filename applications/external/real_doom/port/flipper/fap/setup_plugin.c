// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the setup plugin, see setup_plugin.h.
#include <flipper_application/flipper_application.h>
#include <furi_hal.h>

#include "setup_plugin.h"

static Setup* setup;

// the app's display and log, for the parts below
#define gray_display_set_config(display, config) set_config(config)
#define gray_display_set_overlay(display, overlay, context) \
    setup->set_overlay(display, overlay, context)
#define gray_display_set_stripe(display, on) setup->set_stripe(display, on)
#define gray_display_shift(display, us)      setup->shift(display, us)
#define gray_display_restart(display)        setup->restart(display)
#define trace(...)                           setup->trace(__VA_ARGS__)

#define UI_SCREENS
#define RAWSD_FIND
#include "fzwad.c"
#include "gray_tone.c"

static void set_config(GrayConfig config) {
    GrayLevel* levels = malloc(sizeof(GrayLevel) * MAX_LEVELS);
    levels_make(levels, &config);
    setup->set_config(setup->display, config, levels);
    free(levels);
}

#include "ui.c"
#undef SOLID
#include "calibration.c"
#if !defined FZ_RAM_BUILD
#include "flash_install.c"
#endif
#include "rawsd.c"

// exists while the engine is being written to flash: if the Flipper is reset
// meanwhile, the next start rewrites it without reading the flash first
#define INSTALL_MARKER EXT_PATH("apps_data/flipper_doom/installing")

// ---- text screens ----

static const char* lines[4];

static void text_overlay(Canvas* canvas, void* context) {
    UNUSED(context);
    canvas_set_color(canvas, ColorBlack);
    for(int i = 0; i < 4; i++) {
        canvas_set_font(canvas, i ? FontSecondary : FontPrimary);
        canvas_draw_str(canvas, 2, 12 + i * 14, lines[i]);
    }
}

static void show_text(const char* l0, const char* l1, const char* l2, const char* l3) {
    gray_display_set_overlay(setup->display, NULL, NULL); // (not while the lines change)
    lines[0] = l0, lines[1] = l1, lines[2] = l2, lines[3] = l3;
    memset(setup->frame, 0, GRAY_FRAME_SIZE);
    gray_display_set_overlay(setup->display, text_overlay, NULL);
}

// One of the keys, pressed and let go here: the release of a press begun
// before the screen came up (it may have brought it) does not count.
static InputKey wait_press(uint32_t keys) {
    InputEvent e;
    InputKey pressed = InputKeyMAX;
    furi_message_queue_reset(setup->input);
    while(true) {
        furi_check(furi_message_queue_get(setup->input, &e, FuriWaitForever) == FuriStatusOk);
        if(e.type == InputTypePress) pressed = e.key;
        if(e.type == InputTypeShort && e.key == pressed && (keys >> e.key & 1)) return e.key;
    }
}

#if !defined FZ_RAM_BUILD
static bool back_within(uint32_t ms) {
    InputEvent e;
    while(furi_message_queue_get(setup->input, &e, ms) == FuriStatusOk)
        if(e.type == InputTypeShort && e.key == InputKeyBack) return true;
    return false;
}

static bool fail(const char* l0, const char* l1, const char* l2) {
    show_text(l0, l1, l2, "Back: exit");
    wait_press(1 << InputKeyBack);
    return false;
}
#endif

// The Doom logo on white, a status line and, with permille >= 0, a progress bar.
static void show_splash(const char* status, int permille) {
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

static void find_sectors(File* wad) {
    setup->raw.size = 0;
    if(!setup->raw_reads) return;
    char why[48];
    const bool ok =
        rawsd_find("/apps_data/flipper_doom/FZDOOM.WAD", wad, &setup->raw, why, sizeof(why));
    trace("WAD sector reads: %s (%s)", ok ? "on" : "off", why);
}

#if defined FZ_RAM_BUILD
#include "ram_screens.c"

static bool first_start(Setup* s, bool calibrated) {
    if(!bluetooth_off(s) || !start_screen(s, calibrated)) return false;
    File* wad = storage_file_alloc(s->storage);
    if(storage_file_open(wad, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) find_sectors(wad);
    storage_file_free(wad);
    return true;
}
#else
// ---- the engine ----

static void install_progress(void* context, uint32_t done, uint32_t total) {
    UNUSED(context);
    show_splash("INSTALLING ENGINE", total ? done * 1000 / total : 0);
}

static bool install(File* file, FlashWad* w) {
    const char* error = NULL;
    if(!flash_gap_is_free(&error))
        return fail("Cannot install", error, "Free flash may be in use");
    if(furi_hal_bt_is_active()) {
        show_text(
            "Engine update", "Goes to flash once.", "Turn Bluetooth OFF,", "then come back here");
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
static bool ensure_engine(File* file, FlashWad* w) {
    if(!fzwad_read_lump(setup->storage, "FZLUM", w->lum, FZ_LUM_SIZE))
        return fail("Doom", "FZDOOM.WAD is missing", "or from an older version");
    if(!storage_file_open(file, ENGINE_FILE, FSAM_READ, FSOM_OPEN_EXISTING))
        return fail("Doom", "engine.bin is missing", "Reinstall the app");
    if(!flash_wad_open(file, setup->storage, w)) return fail("Doom", "FZDOOM.WAD is missing", "");
    ui_res_use_file(w->wad, NULL); // the splash's pictures through this file, the only one open

    const bool interrupted = storage_file_exists(setup->storage, INSTALL_MARKER);
    setup->pin_count = w->pin_count;
    trace(
        "engine check, interrupted install: %d, %u WAD pages in flash", interrupted, w->pin_count);
    const FlashImageState state = flash_image_check(file, &setup->hdr, !interrupted, w);
    if(state == FlashImageBadFile)
        return fail("Doom", "engine.bin is damaged", "or for another version");
    if(state == FlashImageMissing && !install(file, w)) return false;
    trace("engine ready");

    find_sectors(w->wad);
    return true;
}

static bool first_start(Setup* s, bool calibrated) {
    show_splash("LOADING...", -1);
    File* file = storage_file_alloc(s->storage);
    FlashWad* w = malloc(sizeof(FlashWad));
    w->wad = storage_file_alloc(s->storage);
    const bool ok = ensure_engine(file, w);
    ui_res_use_file(NULL, NULL);
    storage_file_free(file);
    storage_file_free(w->wad);
    free(w);
    if(ok && !calibrated) calibration_run(s->display, s->frame, &s->gray, s->input, s->storage);
    return ok;
}
#endif

static bool run(Setup* s) {
    setup = s;
    const bool calibrated = !s->first || gray_config_load(s->storage, &s->gray);
    if(s->first) {
        set_config(s->gray);
        gray_display_restart(s->display);
    }
    ui_res_load(s->storage, FZWAD_PATH);
    bool ok = true;
    if(s->first) ok = first_start(s, calibrated);
    if(ok && s->calibrate) calibration_run(s->display, s->frame, &s->gray, s->input, s->storage);
#if defined FZ_RAM_BUILD
    if(s->level_done) level_done(s);
#endif
    if(ok && s->splash) show_splash(s->splash, -1);
    gray_build_lut(s->lum_to_level, &s->gray);
    if(!ok || !ui_res_loaded())
        gray_display_set_overlay(s->display, NULL, NULL); // (this code goes away)
    return ok;
}

static const SetupPluginApi api = {.run = run};

static const FlipperAppPluginDescriptor descriptor = {
    .appid = SETUP_PLUGIN_APPID,
    .ep_api_version = SETUP_PLUGIN_API,
    .entry_point = &api,
};

const FlipperAppPluginDescriptor* doom_setup_ep(void) {
    return &descriptor;
}
