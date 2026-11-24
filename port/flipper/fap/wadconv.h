// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <gui/gui.h>
#include <storage/storage.h>

// FZDOOM.WAD is there and made by this converter, or it is made now from the
// player's doom1.wad (with a screen of its own); false if it cannot be
bool wadconv_ensure(Storage* storage, Gui* gui);
