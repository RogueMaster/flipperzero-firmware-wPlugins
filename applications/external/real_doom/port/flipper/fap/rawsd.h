// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// flipper-doom: reading the WAD straight from the SD card's sectors, see
// rawsd.c. Read only, and only after a check against the file API.
#include <stdbool.h>
#include <stdint.h>

#include <storage/storage.h>

#if defined FZ_RAM_BUILD
#define RAWSD_RUNS 12 // (a card in more pieces: the file API)
#else
#define RAWSD_RUNS 32
#endif

// where the file lies on the card
typedef struct {
    bool high_capacity; // block addressed (SDHC/SDXC)
    uint32_t size; // the file's bytes; 0: not usable
    struct {
        uint32_t first; // the file's sector index where the run starts
        uint32_t lba;
        uint32_t count;
    } runs[RAWSD_RUNS];
    uint8_t run_count;
} RawMap;

// The setup plugin's (RAWSD_FIND): finds the file's sectors (FAT32 or exFAT),
// path from the card's root like "/apps_data/flipper_doom/FZDOOM.WAD", and
// checks them against `file` (open with the file API). False: not usable,
// keep reading through the file API.
bool rawsd_find(const char* path, File* file, RawMap* map, char* why, size_t why_size);

// The app's: read by this map from now on; NULL: no more.
void rawsd_use(const RawMap* map);
// length bytes at pos of the file; false on an SD error, and in the RAM
// version if not whole sectors (no buffer): read it through the file API
bool rawsd_read(uint32_t pos, void* dest, uint16_t length);
