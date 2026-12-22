// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the loader's Doom-style screens, see ui.h.
#include "ui.h"

#include <furi.h>
#include <string.h>

#include "../../platform/fz_graymap.h"
#include "fzwad.h"
#include "ui_res.h"

#if defined UI_SCREENS // (the setup plugin; the game has only the menu)
#define SOLID 0x80 // a pixel not to dither (text, boxes)

struct Ui {
    uint8_t* px; // 128x64: brightness 0..63 | SOLID
    uint8_t* out; // the gray frame being made (also the big logo read)
    uint8_t lut[64];
    uint8_t period, scale;
    Storage* storage;
};

// 4x4 ordered dither: the gradients with only period + 1 levels
static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

typedef char assertScratch[sizeof(struct Ui) + 128 * 64 + GRAY_FRAME_SIZE <= UI_SCRATCH ? 1 : -1];

Ui* ui_open(void* scratch, Storage* storage, const GrayConfig* gray) {
    Ui* ui = scratch;
    memset(ui, 0, sizeof(*ui));
    ui->px = (uint8_t*)scratch + sizeof(*ui);
    ui->out = ui->px + 128 * 64;
    ui->period = gray->period;
    ui->scale = fz_lut_scale(gray->period);
    gray_build_lut(ui->lut, gray);
    ui->storage = storage;
    return ui;
}

void ui_close(Ui* ui) {
    UNUSED(ui);
}

void ui_clear(Ui* ui) {
    memset(ui->px, 63, 128 * 64);
}

static inline void put(Ui* ui, int x, int y, uint8_t value) {
    if((unsigned)x < 128 && (unsigned)y < 64) ui->px[y * 128 + x] = value;
}

// rows of a 4-bit image: 0 transparent, 1..15 brightness
static void image_row(Ui* ui, const uint8_t* row, int w, int x0, int y) {
    for(int x = 0; x < w; x++) {
        const uint8_t n = (row[x >> 1] >> ((x & 1) * 4)) & 15;
        if(n) put(ui, x0 + x, y, (n - 1) * 63 / 14);
    }
}

static void image(Ui* ui, const uint8_t* data, int w, int h, int x0, int y0) {
    for(int y = 0; y < h; y++)
        image_row(ui, data + y * ((w + 1) / 2), w, x0, y0 + y);
}
#endif

// ---- FZUI (ui_res.h) ----

uint8_t ui_font_width[UI_FONT_GLYPHS];
uint8_t ui_font[UI_FONT_GLYPHS * UI_FONT_H];
static uint32_t ui_res_pos; // FZUI in the WAD, 0 until loaded

bool ui_res_load(Storage* storage, const char* wad_path) {
    UNUSED(wad_path);
    uint32_t pos;
    uint16_t size;
    ui_res_pos = 0;
    if(!fzwad_find(storage, "FZUI", &pos, &size) || size != UI_RES_SIZE) return false;
    File* f = storage_file_alloc(storage);
    const bool ok = storage_file_open(f, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
                    storage_file_seek(f, pos + UI_FONT_POS, true) &&
                    storage_file_read(f, ui_font_width, sizeof(ui_font_width)) ==
                        sizeof(ui_font_width) &&
                    storage_file_read(f, ui_font, sizeof(ui_font)) == sizeof(ui_font);
    storage_file_free(f);
    if(ok) ui_res_pos = pos;
    return ok;
}

bool ui_res_loaded(void) {
    return ui_res_pos != 0;
}

static File* res_file;
static FuriMutex* res_lock;

void ui_res_use_file(File* wad, FuriMutex* lock) {
    res_file = wad;
    res_lock = lock;
}

bool ui_res_read(Storage* storage, uint32_t pos, void* dest, uint16_t bytes) {
    if(!ui_res_pos) return false;
    if(res_file) {
        if(res_lock) furi_mutex_acquire(res_lock, FuriWaitForever);
        const bool ok = storage_file_seek(res_file, ui_res_pos + pos, true) &&
                        storage_file_read(res_file, dest, bytes) == bytes;
        if(res_lock) furi_mutex_release(res_lock);
        return ok;
    }
    File* f = storage_file_alloc(storage);
    const bool ok = storage_file_open(f, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
                    storage_file_seek(f, ui_res_pos + pos, true) &&
                    storage_file_read(f, dest, bytes) == bytes;
    storage_file_free(f);
    return ok;
}

bool ui_logo_small_read(Storage* storage, uint8_t* dest) {
    return ui_res_read(
        storage, UI_LOGO_SMALL_POS, dest, (UI_LOGO_SMALL_W + 1) / 2 * UI_LOGO_SMALL_H);
}

#if defined UI_SCREENS
void ui_logo(Ui* ui, int x, int y) {
    // through the out buffer (the splash draws it once)
    const uint16_t bytes = (UI_LOGO_BIG_W + 1) / 2 * UI_LOGO_BIG_H;
    if(ui_res_read(ui->storage, UI_LOGO_BIG_POS, ui->out, bytes))
        image(ui, ui->out, UI_LOGO_BIG_W, UI_LOGO_BIG_H, x, y);
}

static int glyph(char c) {
    if(c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return c >= UI_FONT_FIRST && c <= UI_FONT_LAST ? c - UI_FONT_FIRST : -1;
}

int ui_text_width(const char* s) {
    int w = 0;
    for(; *s; s++)
        w += glyph(*s) < 0 ? UI_FONT_SPACE : ui_font_width[glyph(*s)];
    return w;
}

int ui_text(Ui* ui, int x, int y, const char* s) {
    // the halo first (white around every letter pixel), then the letters
    int end = x;
    for(int pass = 0; pass < 2; pass++) {
        int cx = x;
        for(const char* c = s; *c; c++) {
            const int g = glyph(*c);
            if(g < 0) {
                cx += UI_FONT_SPACE;
                continue;
            }
            for(int r = 0; r < UI_FONT_H; r++) {
                const uint8_t bits = ui_font[g * UI_FONT_H + r];
                for(int b = 0; b < ui_font_width[g]; b++) {
                    if(!(bits >> b & 1)) continue;
                    if(pass == 1)
                        put(ui, cx + b, y + r, 0 | SOLID);
                    else
                        for(int dy = -1; dy <= 1; dy++)
                            for(int dx = -1; dx <= 1; dx++)
                                put(ui, cx + b + dx, y + r + dy, 63 | SOLID);
                }
            }
            cx += ui_font_width[g];
        }
        end = cx;
    }
    return end;
}

void ui_text_center(Ui* ui, int y, const char* s) {
    ui_text(ui, (128 - ui_text_width(s)) / 2, y, s);
}

void ui_box(Ui* ui, int x, int y, int w, int h, uint8_t brightness) {
    for(int yy = y; yy < y + h; yy++)
        for(int xx = x; xx < x + w; xx++)
            put(ui, xx, yy, (brightness * 63 / 15) | SOLID);
}

void ui_progress(Ui* ui, int x, int y, int w, int permille) {
    if(permille < 0) permille = 0;
    if(permille > 1000) permille = 1000;
    ui_box(ui, x, y, w, 6, 0);
    ui_box(ui, x + 1, y + 1, w - 2, 4, 15);
    ui_box(ui, x + 2, y + 2, (w - 4) * permille / 1000, 2, 0);
}

void ui_present(Ui* ui, uint8_t* frame, bool mono) {
    const int period = ui->period, scale = ui->scale;
    for(int y = 0; y < 64; y++) {
        const uint8_t* src = ui->px + y * 128;
        for(int x = 0; x < 128; x++) {
            const uint8_t p = src[x];
            int v;
            if(mono)
                // every subframe the same: a late one (flash writes, SD reads on the
                // shared bus) cannot make it flicker
                v = ((p & SOLID) ? (p & 63) < 32 : (p & 63) * 16 / 63 <= bayer[y & 3][x & 3]) ?
                        period :
                        0;
            else if(p & SOLID)
                v = (ui->lut[p & 63] + scale / 2) / scale;
            else
                v = fz_level(ui->lut[p & 63], scale, bayer[y & 3][x & 3]);
            fz_frame_put(ui->out, x, y, v > period ? period : v);
        }
    }
    memcpy(frame, ui->out, GRAY_FRAME_SIZE);
}
#else
// the game's menu over its frame, with this font
#include "menu_draw.c"
#endif
