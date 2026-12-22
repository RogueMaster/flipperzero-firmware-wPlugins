// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the game without its menu, intermission, finale and cheats,
 * for the RAM build (FZ_LITE, port/flipper/build_blob_ram.sh), where the
 * engine's code is in the heap with everything else. The build leaves out
 * m_menu.c, wi_stuff.c, wi_lib.c, f_finale.c, f_lib.c and m_cheat.c; these
 * are their functions and globals, doing the least:
 * - the game starts on the map the loader names (no menu);
 * - a level's end returns to the loader, which shows its end screen (the
 *   other maps mostly do not fit in the memory left: the full app has them);
 * - Back held returns to the loader.
 */

#if defined FZ_LITE

#include "doomdef.h"
#include "d_event.h"
#include "d_player.h"
#include "globdata.h"
#include "g_game.h"
#include "i_system.h"
#include "m_menu.h"
#include "m_cheat.h"
#include "wi_stuff.h"
#include "f_finale.h"

// m_menu.c
int16_t _g_alwaysRun;
uint16_t _g_gamma;
boolean _g_menuactive;
char _g_savegamestrings[8][8];
int16_t showMessages = 1;

boolean M_Responder(event_t* ev) {
    UNUSED(ev);
    return false;
}

void M_StartControlPanel(void) {
}

void M_StartSaveMenu(void) {
}

const fz_menu_t* M_MenuView(void) {
    return NULL;
}

void M_Drawer(void) {
}

void M_Ticker(void) {
}

void M_Init(void) {
}

// wi_stuff.c: no tally, the loader's end screen
boolean _g_acceleratestage;

void WI_Start(wbstartstruct_t* wbstartstruct) {
    UNUSED(wbstartstruct);
    I_LevelDone();
}

void WI_End(void) {
}

void WI_Ticker(void) {
}

void WI_Drawer(void) {
}

void WI_Init(void) {
}

// f_finale.c: the episode's end is the game's
void F_StartFinale(void) {
    I_Quit();
}

void F_Ticker(void) {
}

void F_Drawer(void) {
}

void F_Init(void) {
}

// m_cheat.c
boolean C_Responder(event_t* ev) {
    UNUSED(ev);
    return false;
}

#endif
