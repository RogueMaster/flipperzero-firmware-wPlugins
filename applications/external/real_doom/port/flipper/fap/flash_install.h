// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: writing the engine image into the free internal flash gap.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <storage/storage.h>

#include "../fz_api.h"

typedef enum {
    FlashImageOk, // installed image matches the file
    FlashImageMissing, // nothing (or another version) installed
    FlashImageBadFile, // the file on the SD card is not a valid image
} FlashImageState;

// Compare the installed image with the image file (header + CRC). With
// read_flash false only the file is checked and the image counts as missing.
#define FZ_LUM_SIZE (256 + 34 * 64) // the light table, FZLUM

// lum: the WAD's FZLUM, FZ_LUM_SIZE bytes, which goes into the image at
// hdr->lum_offset (zeros in engine.bin)
FlashImageState flash_image_check(
    File* file,
    fz_image_header_t* file_header,
    bool read_flash,
    const uint8_t* lum);

// Is it safe to write the gap on this firmware? (its code must end below it)
bool flash_gap_is_free(const char** why);

typedef void (*FlashProgress)(void* context, uint32_t done, uint32_t total);

// Erase the pages and program the image from file. Bluetooth must be off.
bool flash_image_install(
    File* file,
    const fz_image_header_t* header,
    const uint8_t* lum,
    FlashProgress progress,
    void* context,
    const char** error);
