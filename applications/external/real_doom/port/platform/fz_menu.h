// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the game's menus as text. Doom's are pictures made for a
 * bigger screen, unreadable at 120x64; the engine describes the menu on
 * screen instead (M_MenuView) and the loader draws it over the frame in its
 * own font, with a light outline (fz_api_t.menu).
 */

#ifndef FZ_MENU_H
#define FZ_MENU_H

#include <stdint.h>

#define FZ_MENU_ITEMS 8

// the bit the loader sets on the menu's pixels in the gray frame (the
// levels take 7): the engine's next view leaves them (fz_dither)
#define FZ_MENU_OVERLAY 0x80

typedef struct {
    const char* title; // the menu's name
    const char* item[FZ_MENU_ITEMS];
    char value[FZ_MENU_ITEMS][4]; // shown on the right ("ON", "3"), "" for none
    uint8_t count;
    int8_t cursor;
    uint8_t logo; // the main menu: Doom's logo over the items (not the title)
    const char* message; // a question or notice instead of items ('\n' between lines), or NULL
    const char* hud; // no menu: the game's message at the top ("Picked up a clip."), or NULL
} fz_menu_t;

#endif
