// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the loader's Doom graphics, from FZDOOM.WAD's FZUI lump (made
// by the converter from the player's WAD, port/conv/conv_ui.c), so that the
// app holds none of id's data. Until there is one the screens are text.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <storage/storage.h>

// the logos: brightness 0..15, two pixels a byte (low nibble first), rows
// padded to whole bytes, 0 transparent; at these places in FZUI
#define UI_LOGO_BIG_W     123
#define UI_LOGO_BIG_H     60
#define UI_LOGO_BIG_POS   0
#define UI_LOGO_SMALL_W   60
#define UI_LOGO_SMALL_H   29
#define UI_LOGO_SMALL_POS ((UI_LOGO_BIG_W + 1) / 2 * UI_LOGO_BIG_H)

// the menu font, '!'..'_': a width a glyph, then 7 rows a glyph, a byte a row
// (bit 0 leftmost)
#define UI_FONT_H      7
#define UI_FONT_FIRST  33
#define UI_FONT_LAST   95
#define UI_FONT_SPACE  4
#define UI_FONT_GLYPHS (UI_FONT_LAST - UI_FONT_FIRST + 1)
#define UI_FONT_POS    (UI_LOGO_SMALL_POS + (UI_LOGO_SMALL_W + 1) / 2 * UI_LOGO_SMALL_H)
#define UI_RES_SIZE    (UI_FONT_POS + UI_FONT_GLYPHS + UI_FONT_GLYPHS * UI_FONT_H)

extern uint8_t ui_font_width[UI_FONT_GLYPHS];
extern uint8_t ui_font[UI_FONT_GLYPHS * UI_FONT_H];

// FZUI from the WAD: the font into the arrays above; false without one
bool ui_res_load(Storage* storage, const char* wad_path);
bool ui_res_loaded(void);
// bytes of FZUI from pos (the logos, read when drawn)
bool ui_res_read(Storage* storage, uint32_t pos, void* dest, uint16_t bytes);
// while the game has FZDOOM.WAD open, the reads go through its handle (under
// its lock): a second handle to the same file hung the storage; NULL after
void ui_res_use_file(File* wad, FuriMutex* lock);
