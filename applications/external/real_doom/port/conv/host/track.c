// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t track_now, track_peak;
void track_label(const char* s);
const char* track_where = "";
char track_peak_where[64];

void* track_malloc(size_t n) {
    size_t* p = malloc(n + 16);
    if(!p) return NULL;
    p[0] = n;
    track_now += n;
    if(track_now > track_peak) {
        track_peak = track_now;
        strncpy(track_peak_where, track_where, sizeof(track_peak_where) - 1);
    }
    return (char*)p + 16;
}

void* track_calloc(size_t n, size_t m) {
    void* p = track_malloc(n * m);
    if(p) memset(p, 0, n * m);
    return p;
}

void track_free(void* p) {
    if(!p) return;
    size_t* q = (size_t*)((char*)p - 16);
    track_now -= q[0];
    free(q);
}

// with TRACK_LOG set: the heap in use at each label that changes it
void track_label(const char* s) {
    extern const char* track_where;
    static size_t last;
    track_where = s;
    if(getenv("TRACK_LOG") && track_now != last)
        fprintf(stderr, "%-8.8s in use %zu\n", s, track_now), last = track_now;
}

void* track_realloc(void* p, size_t n) {
    void* q = track_malloc(n);
    if(q && p) {
        const size_t old = ((size_t*)((char*)p - 16))[0];
        memcpy(q, p, old < n ? old : n);
        track_free(p);
    }
    return q;
}
