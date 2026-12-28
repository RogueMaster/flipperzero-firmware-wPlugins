#pragma once
/* Rewriting meters.csv from the meter table. When the heap was short at
 * launch the table holds only part of the file, so a save keeps the rows of
 * the old file that the table does not have. Table and kept rows together
 * stay within WMBUS_MAX_METERS, as in a table with room for all: past that
 * the kept rows heard longest ago go, pinned ones last. No furi includes,
 * so it builds in the host tests; the SD files are in meters_file.c. */

#include <stdbool.h>
#include <stddef.h>

#include "favourites.h"
#include "meter_table.h"
#include "meters_store.h"

/* The old file, read twice. */
typedef struct {
    WmbusMetersReadFn read;
    bool (*rewind)(void* ctx); /* back to the first byte */
    void* ctx;
} WmbusMetersOld;

typedef bool (*WmbusMetersWriteFn)(void* ctx, const void* buf, size_t n);

/* Heap that left_out and merge take while they run. */
size_t wmbus_meters_merge_heap(void);

/* How many rows of `old` a save would keep beside those in the table. */
size_t wmbus_meters_left_out(
    const WmbusMetersOld* old,
    const MeterTable* t,
    const WmbusFavourites* pins);

/* Write the new file: header, kept rows of `old` (NULL = there is none),
 * table. It must not be the file `old` reads. False when a write or the
 * rewind failed; the output is then incomplete. */
bool wmbus_meters_merge(
    const WmbusMetersOld* old,
    const MeterTable* t,
    const WmbusFavourites* pins,
    WmbusMetersWriteFn write,
    void* out);
