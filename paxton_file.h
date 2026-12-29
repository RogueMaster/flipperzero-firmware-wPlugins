/**
 * @file paxton_file.h
 * @brief Fobs on the SD card, and the EM4100 key made from one.
 *
 * A .paxton file has the page layout of flipper-hitag2's .hitag files ("Pages" and "Known"), plus
 * the chip, so that nobody has to guess it from the name. The file type differs, so neither app
 * opens the other's files.
 */
#pragma once

#include <storage/storage.h>

#include "paxton_fob.h"

#define PAXTON_FOLDER    EXT_PATH("apps_data/paxton_scribe")
#define PAXTON_EXTENSION ".paxton"

/** Make the folder for the fobs, when there is a card and it has none. */
void paxton_file_make_folder(Storage* storage);

/** For a new name only: when it fails, no file is left behind. */
bool paxton_file_save(Storage* storage, const char* path, const PaxtonFob* fob);

/** @return false for any other file, and fob is left alone */
bool paxton_file_load(Storage* storage, const char* path, PaxtonFob* fob);

typedef enum {
    PaxtonExportFailed,
    PaxtonExportDone,
    PaxtonExportExists, // the same key was there already
    PaxtonExportNameTaken, // a file of that name holds something else, and is unchanged
} PaxtonExport;

/** Write the number as a key for the 125 kHz RFID app. The fob needs info.has_em4100. */
PaxtonExport paxton_file_export(Storage* storage, const PaxtonInfo* info);
