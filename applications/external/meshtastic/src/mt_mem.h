// SPDX-License-Identifier: GPL-3.0-only
// Where the heap goes: what each part of the app took as it started (the heap's free bytes
// before and after it), for `mesh mem`. Other threads allocate too, so a figure can be a
// little off; the parts' sum against the heap at start is the check.
#pragma once

#include <furi.h>
#include "mt_prof.h" // MT_DEV

#if MT_DEV

#define MT_MEM_PARTS 24

typedef struct {
    const char* name;
    int32_t bytes;
} MtMemPart;

typedef struct {
    MtMemPart part[MT_MEM_PARTS];
    uint8_t count;
    size_t last_free; // the heap's free bytes at the last mark
    size_t start_free; // at mt_mem_start
    FuriThreadId app_thread;
} MtMem;

extern MtMem mt_mem;

// Before the first part: the heap now is where the counting starts.
void mt_mem_start(void);

// The part that was allocated since the last mark (or the start).
void mt_mem_mark(const char* name);

#else

static inline void mt_mem_start(void) {
}

static inline void mt_mem_mark(const char* name) {
    UNUSED(name);
}

#endif
