/**
 * Replaces malloc/free for the whole test binary (glibc only; include it from
 * exactly one translation unit). It poisons fresh memory, puts a patterned
 * redzone behind every block and checks it on free, counts live blocks, and can
 * fail a chosen allocation. That makes reading uninitialised memory, writing
 * past a buffer and forgetting a free() visible, which plain asserts on the
 * results cannot be.
 *
 * Memory a test fake owns must come straight from __libc_malloc/__libc_free so
 * it stays out of the live count.
 */
#pragma once

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void* __libc_malloc(size_t size);
extern void __libc_free(void* ptr);

#define GUARD_SLOTS   4096
#define GUARD_REDZONE 512

static void* guard_blocks[GUARD_SLOTS];
static size_t guard_sizes[GUARD_SLOTS];
static long guard_live;
/* The next malloc of exactly this many bytes returns NULL; 0 = never. */
static size_t guard_fail_size;

static unsigned char guard_pattern(size_t i) {
    return (unsigned char)(i * 131U + 17U);
}

void* malloc(size_t size) {
    if(guard_fail_size != 0 && size == guard_fail_size) {
        guard_fail_size = 0;
        return NULL;
    }
    unsigned char* p = __libc_malloc(size + GUARD_REDZONE);
    if(!p) {
        return NULL;
    }
    memset(p, 0xA5, size);
    for(size_t i = 0; i < GUARD_REDZONE; i++) {
        p[size + i] = guard_pattern(i);
    }
    for(size_t s = 0; s < GUARD_SLOTS; s++) {
        if(!guard_blocks[s]) {
            guard_blocks[s] = p;
            guard_sizes[s] = size;
            guard_live++;
            break;
        }
    }
    return p;
}

void free(void* ptr) {
    for(size_t s = 0; ptr && s < GUARD_SLOTS; s++) {
        if(guard_blocks[s] != ptr) {
            continue;
        }
        const unsigned char* tail = (const unsigned char*)ptr + guard_sizes[s];
        for(size_t i = 0; i < GUARD_REDZONE; i++) {
            if(tail[i] != guard_pattern(i)) {
                fprintf(
                    stderr,
                    "heap_guard: write past the end of a %zu-byte block\n",
                    guard_sizes[s]);
                abort();
            }
        }
        guard_blocks[s] = NULL;
        guard_live--;
        break;
    }
    __libc_free(ptr);
}

static void run_leak_checked(void (*test)(void)) {
    const long before = guard_live;
    test();
    assert(guard_live == before);
}
