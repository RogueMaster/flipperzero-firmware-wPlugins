// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the converter's allocations counted on a PC (-include track.h),
// to see its peak against the Flipper's free heap
#include <stddef.h>
void* track_malloc(size_t n);
void* track_calloc(size_t n, size_t m);
void track_free(void* p);
void* track_realloc(void* p, size_t n);
#define realloc(p, n) track_realloc(p, n)
extern const char* track_where; // set where the converter is
void track_label(const char* s);
#define CONV_TRACK(s) track_label(s)
#define malloc(n)     track_malloc(n)
#define calloc(n, m)  track_calloc(n, m)
#define free(p)       track_free(p)
