/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <core/kernel.h>
#include <core/memmgr_heap.h>
#include <stddef.h>
#include <stdint.h>

/* Momentum malloc panics on exhaustion. Check contiguous space while other
 * threads cannot consume it, keeping allocator overhead and SDK headroom.
 * Allocators must be nonblocking malloc/calloc adapters; never call from IRQ. */
typedef void* (*NandOptionalAllocate)(size_t);
static inline void*
    nand_optional_alloc_reserved(size_t size, NandOptionalAllocate allocate, size_t reserve) {
    if(!size || !allocate || reserve > SIZE_MAX - 32u || size > SIZE_MAX - reserve - 32u ||
       furi_kernel_is_irq_or_masked())
        return NULL;
    int32_t previous = furi_kernel_lock();
    if(previous < 0) return NULL;
    void* result = NULL;
    if(memmgr_heap_get_max_free_block() >= size + reserve + 32u) result = allocate(size);
    /* lock() leaves an existing scheduler lock untouched. */
    if(previous == 0) (void)furi_kernel_unlock();
    return result;
}
static inline void* nand_optional_alloc(size_t size, NandOptionalAllocate allocate) {
    return nand_optional_alloc_reserved(size, allocate, 8192u);
}
