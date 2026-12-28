#pragma once
/* Replacing meters.csv so that a crash or a pulled card at any moment leaves
 * one complete list, and the next launch finds it.
 *
 * The firmware renames by removing the target and copying the source, so
 * the new list is written to meters.csv.tmp, then vouched for by
 * meters.csv.ok (its size and CRC-32), and only then takes the place of
 * meters.csv. A .tmp that .ok does not match was cut short while it was
 * written: meters.csv is still whole then. A .tmp that matches was not moved
 * to the end: meters.csv may be cut short.
 *
 * Needs only the storage API, which the host tests replace with a card that
 * fails (tests/fake/). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <storage/storage.h>

/* The three files, by full path. */
typedef struct {
    const char* csv;
    const char* tmp;
    const char* ok;
} MetersSwapPaths;

/* A list being written. */
typedef struct {
    const MetersSwapPaths* paths;
    Storage* storage;
    File* file;
    uint32_t size;
    uint32_t crc;
} MetersSwap;

/* Finish a move that was cut short. Returns the file that holds the list:
 * paths->csv, which may not exist, or paths->tmp if the move failed again. */
const char* meters_swap_settle(Storage* storage, const MetersSwapPaths* paths);

/* Start the new list. False when the old one is still in .tmp, which this
 * would overwrite, or the file can't be created. */
bool meters_swap_begin(MetersSwap* s, Storage* storage, const MetersSwapPaths* paths);

/* Append to it (a WmbusMetersWriteFn; ctx is the MetersSwap). */
bool meters_swap_write(void* ctx, const void* buf, size_t n);

/* Close it and make it meters.csv, or drop it when `good` is false. Call it
 * after every begin that succeeded, with meters.csv closed. False when the
 * new list was dropped, or is complete but still in .tmp. */
bool meters_swap_end(MetersSwap* s, bool good);

/* Remove all three. */
bool meters_swap_clear(Storage* storage, const MetersSwapPaths* paths);
