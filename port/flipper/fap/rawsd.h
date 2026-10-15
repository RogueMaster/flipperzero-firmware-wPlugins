// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// flipper-doom: reading the WAD straight from the SD card's sectors, see
// rawsd.c. Read only, and only after a check against the file API.
#include <stdbool.h>
#include <stdint.h>

#include <storage/storage.h>

// Finds the file's sectors (FAT32 or exFAT), path from the card's root like
// "/apps_data/flipper_doom/FZDOOM.WAD", and checks them against `file` (open
// with the file API). False: not usable, keep reading through the file API.
bool rawsd_open(const char* path, File* file, char* why, size_t why_size);

// length bytes at pos of the file; false on an SD error (read it again through
// the file API)
bool rawsd_read(uint32_t pos, void* dest, uint16_t length);

void rawsd_close(void);
