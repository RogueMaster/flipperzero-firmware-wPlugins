#pragma once

#include <furi.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <storage/storage.h>

#include "vbe_num.h"

#define VBE_STEP_PRESET_COUNT 4 // 1 / 10 / 100 / 1000
#define VBE_STEP_INDEX_CUSTOM VBE_STEP_PRESET_COUNT
#define VBE_STEP_INDEX_COUNT  (VBE_STEP_PRESET_COUNT + 1)

#define VBE_STEP_MIN            1UL
#define VBE_STEP_MAX            2147483647UL
#define VBE_STEP_DEFAULT_CUSTOM 250UL

typedef struct {
    uint8_t step_index; // 0..3 = preset, 4 = custom
    uint32_t custom_step; // VBE_STEP_MIN..VBE_STEP_MAX
    bool sound; // beeps while reading and writing (the Flipper's own sound setting still applies)
    FuriString* key_file; // last key file picked (empty = none); used from phase 5
} VbeSettings;

void vbe_settings_init(VbeSettings* settings);
void vbe_settings_free(VbeSettings* settings);

/** Loads settings; on any problem the defaults are kept. Returns true if a file was read. */
bool vbe_settings_load(Storage* storage, VbeSettings* settings);
bool vbe_settings_save(Storage* storage, const VbeSettings* settings);

/** The step currently in effect (preset or custom). */
uint32_t vbe_settings_get_step(const VbeSettings* settings);

typedef enum {
    VbeDumpLoadOk,
    VbeDumpLoadCannotRead,
    VbeDumpLoadNotMfClassic,
    VbeDumpLoadMini,
    VbeDumpLoad4K,
} VbeDumpLoadResult;

/** Loads an official .nfc file; `out` is only filled when the result is Ok (MIFARE Classic 1K). */
VbeDumpLoadResult vbe_dump_load(const char* path, MfClassicData* out);

/** `<dir>/<name>_vbe.nfc` for a dump at `in_path` (a trailing `_vbe` in the name is not doubled). */
void vbe_dump_output_path(const char* in_path, FuriString* out_path);

/** Saves via `<path>.tmp`. If the final step fails, `*tmp_kept` is set when the complete new copy
 *  was left as `<path>.tmp` (the old file is put back). `tmp_kept` may be NULL. */
bool vbe_dump_save(const MfClassicData* data, const char* path, bool* tmp_kept);

#define VBE_LAYOUTS_MAX     32
#define VBE_LAYOUT_NAME_MAX 14

/** A named field, available on every card (layouts are global). */
typedef struct {
    char name[VBE_LAYOUT_NAME_MAX + 1];
    VbeField field;
} VbeLayout;

/** Fills `layouts` (capacity VBE_LAYOUTS_MAX) and returns how many were read. Entries that are
 *  not valid fields (block 3, offset + length > 16, ...) are skipped, so a hand-edited file can
 *  never make the app address a trailer. */
uint8_t vbe_layouts_load(Storage* storage, VbeLayout* layouts);
bool vbe_layouts_save(Storage* storage, const VbeLayout* layouts, uint8_t count);
