// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: demand pager for read-only WAD data.
 *
 * There is no MMU, so instead of keeping the WAD directory and the SEGS, NODES,
 * BLOCKMAP and REJECT lumps in the zone, the engine copies the records it needs
 * out of a small LRU cache of 512-byte WAD file pages, read from the SD card
 * on a miss.
 */

#ifndef FZ_PAGER_H
#define FZ_PAGER_H

#include <stdint.h>

#if !defined PG_PAGE_SIZE
#define PG_PAGE_SIZE 512
#endif

#if !defined PG_SLOTS
#define PG_SLOTS 16
#endif

// Forget every cached page.
void PG_Flush(void);

// Pages kept outside the cache (in the internal flash): count page numbers in
// ascending order, and their data one after another.
void PG_SetPins(const uint16_t* pages, const void* data, int16_t count);

// zone kept free for play when the level setup lends the rest to the cache:
// play takes a few hundred bytes (the simulator's maps and demo), the rest
// is the cached sprites', and when it runs out a chunk of pages goes back
#if !defined PG_ZONE_RESERVE
#define PG_ZONE_RESERVE (1024L)
#endif
// the chunk lent last, the first to go back
#define PG_ZONE_SMALL_CHUNK \
    (2560L) // the lump names' hash fits (2.1 KB, W_GetNumForName in a menu)

// More slots in memory the caller lends (the zone a loaded level leaves
// free), until PG_RemovePages; their pages are forgotten then.
void PG_AddPages(void* memory, uint32_t bytes);
void PG_RemovePages(void);

// More slots for good in memory never given back (the RAM build's start-up
// code when done, see D_DoomMain): once, before any PG_AddPages.
void PG_AddFixedPages(void* memory, uint32_t bytes);

// When the zone runs out: give the last chunk added back (Z_Free its
// block); false if there are none.
boolean PG_ReleasePages(void);

// Copy length bytes at WAD file position pos into dest.
void PG_Read(uint32_t pos, void* dest, uint16_t length);

// Statistics for tuning: page misses and bytes read.
extern uint32_t pg_misses, pg_bytes;

#endif
