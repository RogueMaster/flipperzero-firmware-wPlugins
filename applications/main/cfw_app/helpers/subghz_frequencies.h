#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <storage/storage.h>

/** Replace the frequency lists in a Sub-GHz settings file.
 *
 * Everything else in the file (default frequency, custom presets, comments) is kept.
 * A missing file, or one the Sub-GHz app would reject, is replaced by a new one.
 *
 * @return     true if the file was saved
 */
bool subghz_frequencies_save(
    Storage* storage,
    const char* path,
    bool add_standard,
    const uint32_t* frequencies,
    size_t frequencies_count,
    const uint32_t* hopper_frequencies,
    size_t hopper_frequencies_count);
