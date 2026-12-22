// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: demand pager for read-only WAD data, see fz_pager.h.
 *
 * The pages are a static LRU cache of their own. (Putting them in the zone as
 * purgeable blocks, to share the memory with cached textures, was tried: the
 * two then evict each other and E1M1 spent ~26 ms per frame on SD reads.)
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "compiler.h"
#include "w_wad.h"
#include "z_zone.h"

#include "fz_pager.h"

#define NO_PAGE 0xffff
#define HINTS   128 // power of 2

typedef struct {
    uint16_t page; // WAD file page, NO_PAGE = empty
    uint16_t stamp; // last use, for LRU
} pgslot_t;

#ifndef MAX_SLOTS // (the RAM build, with a small zone, takes fewer)
#define MAX_SLOTS 127 // slot numbers fit hint[]
#endif
#define MAX_CHUNKS 4

static pgslot_t slots[MAX_SLOTS];
static uint8_t static_pages[PG_SLOTS][PG_PAGE_SIZE];

// flipper-doom: with the level loaded, the zone the level does not need
// gives more slots (PG_AddPages), in up to MAX_CHUNKS pieces: slot
// PG_SLOTS + n is page n of the chunks, one after another. More pages matter:
// the sight checks of a big level walk through most of its NODES, SEGS and
// LINEDEFS.
static uint8_t* chunks[MAX_CHUNKS];
static int16_t chunk_end[MAX_CHUNKS]; // slot after the chunk's last
static int16_t numchunks;
static int16_t numslots = PG_SLOTS;

// More pages for good (PG_AddFixedPages), after the static ones: slot
// PG_SLOTS + n of them is page n of fixed; the chunks' slots come after.
static uint8_t* fixed;
static int16_t numfixed = PG_SLOTS; // slot after the last fixed one

static uint16_t clock;
static int16_t last; // slot of the previous hit, checked first
static int8_t hint[HINTS]; // page & (HINTS - 1) -> a slot it was in, to skip the scan
static boolean initialized;

uint32_t pg_misses, pg_bytes;

#if defined FZ_POSTRACE
void PT_Record(uint8_t type, uint32_t pos, uint16_t length);
#endif

// the stamps are 16-bit and compared by their difference, right while no
// slot is 32768 uses old: every 16384 uses the older ones are brought to
// 12288 back (still the oldest; only their order among themselves is lost)
static uint16_t PG_Tick(void) {
    if(!(++clock & 0x3fff))
        for(int16_t i = 0; i < numslots; i++)
            if((uint16_t)(clock - slots[i].stamp) > 0x3000) slots[i].stamp = clock - 0x3000;
    return clock;
}

static uint8_t* PG_Slot(int16_t i) {
    if(i < PG_SLOTS) return static_pages[i];
    if(i < numfixed) return fixed + (uint32_t)(i - PG_SLOTS) * PG_PAGE_SIZE;
    int16_t c = 0, first = numfixed;
    while(i >= chunk_end[c])
        first = chunk_end[c++];
    return chunks[c] + (uint32_t)(i - first) * PG_PAGE_SIZE;
}

void PG_Flush(void) {
    for(int16_t i = 0; i < numslots; i++)
        slots[i].page = NO_PAGE;
    last = 0;
    initialized = true;
#if defined FZ_POSTRACE
    PT_Record(4, 0, 0);
#endif
}

void PG_AddPages(void* memory, uint32_t bytes) {
    int16_t n = bytes / PG_PAGE_SIZE;
    if(n > MAX_SLOTS - numslots) n = MAX_SLOTS - numslots;
    if(n <= 0 || numchunks == MAX_CHUNKS) return;
    chunks[numchunks] = memory;
    for(int16_t i = numslots; i < numslots + n; i++)
        slots[i].page = NO_PAGE;
    numslots += n;
    chunk_end[numchunks++] = numslots;
#if defined FZ_MEMTRACE
    printf("page cache: %d + %d pages\n", PG_SLOTS, numslots - PG_SLOTS);
#endif
#if defined FZ_POSTRACE
    PT_Record(3, numslots, 0);
#endif
}

// Memory that is never given back, as more static pages: once, before any
// chunk (the RAM build's start-up code, done with, see D_DoomMain).
void PG_AddFixedPages(void* memory, uint32_t bytes) {
    int16_t n = bytes / PG_PAGE_SIZE;
    if(n > MAX_SLOTS - numslots) n = MAX_SLOTS - numslots;
    if(n <= 0 || fixed || numchunks) return;
    fixed = memory;
    for(int16_t i = numslots; i < numslots + n; i++)
        slots[i].page = NO_PAGE;
    numfixed = numslots = PG_SLOTS + n;
    printf("page cache: %d + %d fixed pages\n", PG_SLOTS, n);
}

// The last chunk back to the zone (the level lends a small one last, see
// P_SetupLevel), its pages forgotten: the zone ran out.
boolean PG_ReleasePages(void) {
    if(!numchunks) return false;
    numchunks--;
    numslots = numchunks ? chunk_end[numchunks - 1] : numfixed;
    if(last >= numslots) last = 0;
    Z_Free(chunks[numchunks]);
#if defined FZ_MEMTRACE
    printf("page cache: %d + %d pages (a chunk given back)\n", PG_SLOTS, numslots - PG_SLOTS);
#endif
#if defined FZ_POSTRACE
    PT_Record(3, numslots, 0);
#endif
    return true;
}

void PG_RemovePages(void) {
    numchunks = 0;
    numslots = numfixed;
    if(last >= numfixed) last = 0;
    memset(hint, 0, sizeof(hint));
#if defined FZ_POSTRACE
    PT_Record(3, numslots, 0);
#endif
}

#if defined FZ_PGTRACE
#include <stdio.h>
FILE* pg_trace;
#endif

#if defined FZ_POSTRACE
// the simulator's access trace for tools/layoutsim.py: every logical read
// (1: paged, 2: direct) with its position and length, the frames (0) and the
// number of page slots (3), little endian
#include <stdio.h>
FILE* pos_trace;
boolean pg_filling; // the pager's own page reads are not logical reads
void PT_Record(uint8_t type, uint32_t pos, uint16_t length) {
    if(!pos_trace) return;
    extern int16_t fz_reading_for;
    uint8_t rec[8] = {
        type, (uint8_t)fz_reading_for, pos, pos >> 8, pos >> 16, pos >> 24, length, length >> 8};
    fwrite(rec, 1, sizeof(rec), pos_trace);
}
#endif

static const uint8_t* PG_Page(uint16_t page) {
#if defined FZ_PGTRACE
    if(pg_trace) fwrite(&page, 2, 1, pg_trace);
#endif
    if(!initialized) PG_Flush();

    if(slots[last].page == page) {
        slots[last].stamp = PG_Tick();
        return PG_Slot(last);
    }
    int8_t* h = &hint[page & (HINTS - 1)];
    if(*h < numslots && slots[*h].page == page) {
        last = *h;
        slots[last].stamp = PG_Tick();
        return PG_Slot(last);
    }

    // the victim: an empty slot if there is one (its stamp is stale), else
    // the least recently used
    int16_t victim = 0;
    boolean empty = false;
    for(int16_t i = 0; i < numslots; i++) {
        if(slots[i].page == page) {
            slots[i].stamp = PG_Tick();
            last = *h = i;
            return PG_Slot(i);
        }
        if(slots[i].page == NO_PAGE) {
            victim = i;
            empty = true;
        } else if(!empty && (int16_t)(slots[i].stamp - slots[victim].stamp) < 0)
            victim = i;
    }

    uint32_t pos = (uint32_t)page * PG_PAGE_SIZE;
    uint16_t length = PG_PAGE_SIZE;
    if(pos + length > W_FileSize()) length = W_FileSize() - pos;

#if defined FZ_POSTRACE
    PT_Record(5, page, victim);
    pg_filling = true;
#endif
    W_ReadRaw(pos, PG_Slot(victim), length);
#if defined FZ_POSTRACE
    pg_filling = false;
#endif
    pg_misses++;
    pg_bytes += length;

    slots[victim].page = page;
    slots[victim].stamp = PG_Tick();
    last = *h = victim;
    return PG_Slot(victim);
}

void PG_Read(uint32_t pos, void* dest, uint16_t length) {
#if defined FZ_POSTRACE
    PT_Record(1, pos, length);
#endif
    uint8_t* d = dest;
    while(length) {
        uint16_t within = pos % PG_PAGE_SIZE;
        uint16_t chunk = PG_PAGE_SIZE - within;
        if(chunk > length) chunk = length;

        memcpy(d, PG_Page(pos / PG_PAGE_SIZE) + within, chunk);
        d += chunk;
        pos += chunk;
        length -= chunk;
    }
}
