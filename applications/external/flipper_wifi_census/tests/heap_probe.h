#pragma once

#include <stddef.h>

// Replaces the allocator of a test binary with one that counts. A routine that must give its
// memory back is run in a loop: a leak leaves the count higher after every pass. Counting
// allocations rather than reading the allocator's byte totals keeps the answer exact whatever
// its caches do. Include it from the one translation unit of a test that wants it.
extern void* __libc_malloc(size_t n);
extern void* __libc_calloc(size_t n, size_t size);
extern void* __libc_realloc(void* p, size_t n);
extern void __libc_free(void* p);

static long g_live_allocations = 0;
static size_t g_largest_request = 0;

static void note_request(size_t n) {
    g_largest_request = n > g_largest_request ? n : g_largest_request;
}

void* malloc(size_t n) {
    note_request(n);
    void* p = __libc_malloc(n);
    g_live_allocations += (p != NULL);
    return p;
}

void* calloc(size_t n, size_t size) {
    note_request(n * size);
    void* p = __libc_calloc(n, size);
    g_live_allocations += (p != NULL);
    return p;
}

void* realloc(void* p, size_t n) {
    note_request(n);
    void* q = __libc_realloc(p, n);
    g_live_allocations += (p == NULL && q != NULL);
    return q;
}

void free(void* p) {
    g_live_allocations -= (p != NULL);
    __libc_free(p);
}

static inline long live_allocations(void) {
    return g_live_allocations;
}

// The largest single block asked for since the last call: how much a routine needed at its peak.
static inline size_t take_largest_request(void) {
    const size_t n = g_largest_request;
    g_largest_request = 0;
    return n;
}

#define HEAP_PASSES 64
