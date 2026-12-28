/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_ring.h"
#include <stdbool.h>

enum {
    SniffMemoryRing,
    SniffMemoryLive,
    SniffMemoryWorkspace,
    SniffMemoryCount
};

typedef struct {
    size_t (*free_heap)(void*);
    size_t (*max_block)(void*);
    void* (*allocate)(size_t, void*);
    void (*release)(void*, void*);
    void* context;
} SniffAllocator;

typedef struct {
    uint32_t initial_heap, initial_block;
    uint32_t final_heap, final_block, attempts, ring_samples;
} SniffMemoryStats;

/* Empty output on failure; caller owns every block on success. All trial
 * allocations happen before NFC acquire and are rolled back before a retry. */
bool sniff_memory_plan(
    void* blocks[SniffMemoryCount],
    const size_t fixed[SniffMemoryCount],
    const SniffAllocator* allocator,
    SniffMemoryStats* stats);
