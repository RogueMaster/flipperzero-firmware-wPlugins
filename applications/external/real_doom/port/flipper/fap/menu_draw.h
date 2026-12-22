// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stdint.h>

#include "../../platform/fz_menu.h"

// Doom's small logo (FZUI, ui_res.h): 4 bits a pixel, 0 transparent
#define MENU_LOGO_W     60
#define MENU_LOGO_H     29
#define MENU_LOGO_BYTES ((MENU_LOGO_W + 1) / 2 * MENU_LOGO_H)

// the menu over a gray frame (128x64, a darkness level 0..period a pixel);
// logo: the small logo for the main menu, or NULL
void menu_draw(uint8_t* frame, uint8_t period, const fz_menu_t* menu, const uint8_t* logo);
