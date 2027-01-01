#pragma once
/* The meter table: up to WMBUS_MAX_METERS rows, each allocated when it is
 * first needed, with its telegrams in blocks of their own of their real
 * length. No furi includes, so it builds in the host tests; the caller reads
 * the heap and passes what the table may take of it (`spare`, from
 * meter_table_spare). The firmware's malloc crashes instead of returning
 * NULL, so nothing is allocated beyond that.
 *
 * A row is freed only by meter_table_clear: eviction rewrites it in place,
 * so a row pointer or index stays valid until then. The data of its frames
 * is valid only until the row's next telegram. Not
 * thread-safe: the app guards its table with app->lock. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "favourites.h"
#include "meter.h"
#include "meter_data.h"
#include "settings.h"

/* Heap left for everything allocated after the rows: the SD log, file buffers
 * for saving and export, and the screens' own strings. The worker, the Scan
 * and Detail screens, a driver pack and the external CC1101's plugin
 * come on top while they are not there yet (meters_db_spare). */
#define METER_TABLE_HEAP_RESERVE  (8 * 1024)
/* The largest free block that must exist before a row is taken from the
 * heap: the total can look fine while the heap is in pieces too small for
 * a thread stack. */
#define METER_TABLE_BLOCK_RESERVE (4 * 1024)

typedef struct {
    WmbusMeter* rows[WMBUS_MAX_METERS]; /* [0, count) are allocated */
    size_t count;
} MeterTable;

/* What one allocation costs on top of its size: the heap's block header. */
#define METER_TABLE_BLOCK_OVERHEAD 8
/* The most a row can take for its first telegram. A row is added only while
 * this much is spare, so that the telegram of the newest one, not known yet,
 * has room too. */
#define METER_ROW_MAX              (sizeof(WmbusMeter) + WMBUS_FRAME_MAX + 2 * METER_TABLE_BLOCK_OVERHEAD)

/* The most that counts as held (meter_table_held). While meters.csv is read
 * its buffers and the open file take 2592 bytes. It is also how far the heap may
 * go below the reserve until they are freed: 5.4 KB of it stay free even then. */
#define METER_TABLE_HELD_MAX 2624

/* What the caller holds only while it loads rows, by the free heap before it
 * took that and after. Another thread may allocate in between, hence the
 * limit. */
size_t meter_table_held(size_t free_before, size_t free_after);

/* Bytes the table may take from the heap now; 0 when it is short or in
 * pieces. `held` (from meter_table_held, else 0) is given back once the rows
 * are loaded, so the reserve may include it; the largest block may not. */
size_t meter_table_spare(size_t free_heap, size_t max_free_block, size_t held);

/* The row of (m, id), or NULL. */
WmbusMeter* meter_table_find(const MeterTable* t, uint16_t m, uint32_t id);

/* A zeroed row with manuf and id set, for a meter that has none. It is a
 * new one while the table is not full and a row is spare; else the least
 * recently heard row is reused, one that the type filter `want` hides before
 * the others, a pinned one only when all are pinned.
 * NULL when a row may not be allocated and there is none to reuse. That is also
 * so for an unpinned meter that `want` hides (`wanted` false) when only pinned
 * rows and rows that it shows are left: they are not given up for it. */
WmbusMeter* meter_table_insert(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    WmbusTypeFilter want,
    bool wanted,
    uint16_t m,
    uint32_t id);

/* Give a row of the table its latest telegram of one kind. The
 * block is replaced when it is too small and a larger one is spare;
 * without that the row has no telegram of the kind (len 0), as the one before
 * is not what was heard last. It does not
 * shrink until the row goes to another meter, so that a meter with telegrams
 * of two lengths does not keep moving it. */
void meter_table_set_frame(
    WmbusMeter* row,
    MeterKind kind,
    size_t spare,
    const uint8_t* data,
    size_t len);

/* Add a row read from meters.csv. A full table ignores it. Without a spare
 * row it replaces the loaded row heard longest ago (by last_rtc, those that
 * `want` hides first, pinned last) if it ranks above that one and its data
 * fits uncut, and is left out otherwise. Rows left out stay in the file: see meters_merge.h. */
void meter_table_load(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    WmbusTypeFilter want,
    const WmbusMeter* loaded);

/* Free every row. */
void meter_table_clear(MeterTable* t);
