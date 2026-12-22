// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the grays' tones by the calibration (the setup plugin's part:
// the levels' tones, the game's brightness table, the saved calibration)
#include "../../platform/fz_graymap.h"
#include "../../graylab/graylab_core.h"
#include "calibration.h"

static void levels_make(GrayLevel* levels, const GrayConfig* config) {
    const PixelResponse r = {config->rise, config->fall};
    const int count = palette_make(levels, GRAY_SYNC_PERIOD, &r, 1000000.0f / config->rate1000);
    furi_check(count == GRAY_SYNC_LEVELS + 1);
}

// luminance to level * 16 + fraction, by the levels' tones on this panel
static void gray_build_lut(uint8_t lut[64], const GrayConfig* config) {
    GrayLevel* pal = malloc(sizeof(GrayLevel) * MAX_LEVELS);
    const int count = GRAY_SYNC_LEVELS + 1;
    levels_make(pal, config);
    for(int lum = 0; lum < 64; lum++) {
        const float dark = fz_powf(1.0f - lum / 63.0f, config->gamma);
        int l = 0;
        while(l < count - 2 && dark >= pal[l + 1].mean)
            l++;
        int part = (int)((dark - pal[l].mean) / (pal[l + 1].mean - pal[l].mean) * 16 + 0.5f);
        lut[lum] = l * 16 + CLAMP(part, 16, 0);
    }
    free(pal);
}

#define LAB_FILE EXT_PATH("apps_data/graylab/lcd.conf") // Gray Lab's: the same first four

static bool lcd_conf_read(Storage* storage, const char* path, GrayConfig* config) {
    char text[96] = {0};
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING))
        storage_file_read(f, text, sizeof(text) - 1);
    storage_file_free(f);
    int rate, restart, rise, fall, gamma = 100;
    if(sscanf(
           text,
           "rate1000=%d restart_us=%d rise_us=%d fall_us=%d gamma=%d",
           &rate,
           &restart,
           &rise,
           &fall,
           &gamma) < 4 ||
       rate < 50000 || rate > 120000 || restart < 0 || rise < 5000 || fall < 5000 || gamma < 20 ||
       gamma > 400)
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

static bool gray_config_load(Storage* storage, GrayConfig* config) {
    return lcd_conf_read(storage, LCD_FILE, config) || lcd_conf_read(storage, LAB_FILE, config);
}
