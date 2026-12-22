// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: a lump of FZDOOM.WAD for the loader (the engine's directory:
// 16-bit sizes, 0 for the few bigger lumps)
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <storage/storage.h>

#define FZWAD_PATH EXT_PATH("apps_data/flipper_doom/FZDOOM.WAD")

// the lump's place and its directory size; false if the file has no such lump
bool fzwad_find(Storage* storage, const char* name, uint32_t* pos, uint16_t* size);
// size bytes of the lump into dest, which must be exactly its size
bool fzwad_read_lump(Storage* storage, const char* name, void* dest, uint16_t size);
