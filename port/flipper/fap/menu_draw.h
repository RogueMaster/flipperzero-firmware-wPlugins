// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stdint.h>

#include "../../platform/fz_menu.h"

// the menu over a gray frame (128x64, a darkness level 0..period a pixel)
void menu_draw(uint8_t* frame, uint8_t period, const fz_menu_t* menu);
