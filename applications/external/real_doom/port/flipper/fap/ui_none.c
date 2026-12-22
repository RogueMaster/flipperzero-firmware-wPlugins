// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: no Doom-style screens, for the RAM build (fap_ram), where
// their code and graphics do not fit beside the engine. The same calls as
// ui.c (and menu_draw.c, which it includes): the graphics never load, so the
// loader shows its plain text screens, and the game's messages are not drawn.

#include "ui.h"
#include "ui_res.h"
#include "menu_draw.h"

Ui* ui_open(void* scratch, Storage* storage, const GrayConfig* gray) {
    UNUSED(scratch);
    UNUSED(storage);
    UNUSED(gray);
    return NULL;
}

void ui_close(Ui* ui) {
    UNUSED(ui);
}

void ui_clear(Ui* ui) {
    UNUSED(ui);
}

void ui_logo(Ui* ui, int x, int y) {
    UNUSED(ui);
    UNUSED(x);
    UNUSED(y);
}

bool ui_logo_small_read(Storage* storage, uint8_t* dest) {
    UNUSED(storage);
    UNUSED(dest);
    return false;
}

int ui_text_width(const char* text) {
    UNUSED(text);
    return 0;
}

int ui_text(Ui* ui, int x, int y, const char* text) {
    UNUSED(ui);
    UNUSED(y);
    UNUSED(text);
    return x;
}

void ui_text_center(Ui* ui, int y, const char* text) {
    UNUSED(ui);
    UNUSED(y);
    UNUSED(text);
}

void ui_box(Ui* ui, int x, int y, int w, int h, uint8_t brightness) {
    UNUSED(ui);
    UNUSED(x);
    UNUSED(y);
    UNUSED(w);
    UNUSED(h);
    UNUSED(brightness);
}

void ui_progress(Ui* ui, int x, int y, int w, int permille) {
    UNUSED(ui);
    UNUSED(x);
    UNUSED(y);
    UNUSED(w);
    UNUSED(permille);
}

void ui_present(Ui* ui, uint8_t* frame, bool mono) {
    UNUSED(ui);
    UNUSED(frame);
    UNUSED(mono);
}

bool ui_res_load(Storage* storage, const char* wad_path) {
    UNUSED(storage);
    UNUSED(wad_path);
    return false;
}

bool ui_res_loaded(void) {
    return false;
}

bool ui_res_read(Storage* storage, uint32_t pos, void* dest, uint16_t bytes) {
    UNUSED(storage);
    UNUSED(pos);
    UNUSED(dest);
    UNUSED(bytes);
    return false;
}

void ui_res_use_file(File* wad, FuriMutex* lock) {
    UNUSED(wad);
    UNUSED(lock);
}

void menu_draw(uint8_t* frame, uint8_t period, const fz_menu_t* menu, const uint8_t* logo) {
    UNUSED(frame);
    UNUSED(period);
    UNUSED(menu);
    UNUSED(logo);
}
