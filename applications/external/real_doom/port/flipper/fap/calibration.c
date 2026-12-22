// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: per-device screen calibration, a part of the setup plugin
 * (setup_plugin.c). How a blinking pixel looks depends on the panel, so the
 * player tunes it once (calib_sync.c), saved to lcd.conf.
 */

#include <furi.h>
#include <input/input.h>

#include "../../platform/fz_graymap.h"
#include "../../graylab/graylab_core.h"
#include "calibration.h"
#include "ui_res.h"

#define CONFIG_DIR EXT_PATH("apps_data/flipper_doom")

static const uint8_t bayer4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// The test screen: the Doom logo at the left as the game shows its grays with
// these settings, a strip under it (the tone gradient), and at the right the step's controls (the overlay).
#define PICTURE_W 72
#define LOGO_Y    3
#define LOGO_H    (UI_LOGO_BIG_H * PICTURE_W / UI_LOGO_BIG_W)
#define STRIP_Y   (LOGO_Y + LOGO_H + 3)
#define PANEL_X   (PICTURE_W + 2)

typedef struct {
    uint8_t lut[64];
    uint8_t scale, period;
} Tone;

// a brightness 0..63 at (x, y), dithered as the game does
static void put_lum(uint8_t* frame, const Tone* t, int x, int y, int lum) {
    uint8_t level = fz_level(t->lut[lum], t->scale, bayer4[y & 3][x & 3]);
    fz_frame_put(frame, x, y, level > t->period ? t->period : level);
}

// the big logo (4 bits a pixel, 0 transparent, 1..15 brightness), scaled
// down: each pixel the mean of those it covers
#define LOGO_ROW  ((UI_LOGO_BIG_W + 1) / 2)
#define LOGO_READ 10 // rows a read
static void draw_logo(uint8_t* frame, const Tone* t, Storage* storage) {
    uint8_t rows[LOGO_READ][LOGO_ROW];
    uint16_t sum[PICTURE_W] = {0};
    uint8_t count[PICTURE_W] = {0};
    for(int sy = 0; sy < UI_LOGO_BIG_H; sy++) {
        if(sy % LOGO_READ == 0 &&
           !ui_res_read(storage, UI_LOGO_BIG_POS + sy * LOGO_ROW, rows, sizeof(rows)))
            return;
        const uint8_t* row = rows[sy % LOGO_READ];
        for(int sx = 0; sx < UI_LOGO_BIG_W; sx++) {
            const int n = (row[sx >> 1] >> ((sx & 1) * 4)) & 15;
            const int x = sx * PICTURE_W / UI_LOGO_BIG_W;
            sum[x] += n ? (n - 1) * 63 / 14 : 63; // (on white)
            count[x]++;
        }
        const int y = sy * LOGO_H / UI_LOGO_BIG_H;
        if(sy + 1 < UI_LOGO_BIG_H && (sy + 1) * LOGO_H / UI_LOGO_BIG_H == y) continue;
        for(int x = 0; x < PICTURE_W; x++)
            put_lum(frame, t, x, LOGO_Y + y, sum[x] / count[x]);
        memset(sum, 0, sizeof(sum));
        memset(count, 0, sizeof(count));
    }
}
typedef char assertLogoRows[UI_LOGO_BIG_H % LOGO_READ == 0 ? 1 : -1];

void calibration_picture(uint8_t* frame, const GrayConfig* config, Storage* storage) {
    Tone t;
    gray_build_lut(t.lut, config);
    t.scale = fz_lut_scale(config->period);
    t.period = config->period;
    memset(frame, 0, GRAY_FRAME_SIZE);
    draw_logo(frame, &t, storage);
    for(int y = STRIP_Y; y < 64; y++)
        for(int x = 0; x < PICTURE_W; x++) // the game's tones, white to black: an even fade?
            put_lum(frame, &t, x, y, 63 - x * 63 / (PICTURE_W - 1));
}

#include "calib_sync.c"
