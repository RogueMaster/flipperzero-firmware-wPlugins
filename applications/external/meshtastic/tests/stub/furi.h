// SPDX-License-Identifier: GPL-3.0-only
// Just enough of the Flipper's furi.h for host tests of code that locks a mutex.
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define furi_check(x) assert(x)
#define UNUSED(x)     (void)(x)
#define COUNT_OF(a)   (sizeof(a) / sizeof((a)[0]))
typedef struct FuriMutex FuriMutex;
typedef enum {
    FuriMutexTypeNormal
} FuriMutexType;
typedef enum {
    FuriStatusOk
} FuriStatus;
#define FuriWaitForever 0xFFFFFFFFu
static inline FuriMutex* furi_mutex_alloc(FuriMutexType t) {
    (void)t;
    return (FuriMutex*)malloc(1);
}
static inline void furi_mutex_free(FuriMutex* m) {
    free(m);
}
static inline FuriStatus furi_mutex_acquire(FuriMutex* m, uint32_t t) {
    (void)m;
    (void)t;
    return FuriStatusOk;
}
static inline FuriStatus furi_mutex_release(FuriMutex* m) {
    (void)m;
    return FuriStatusOk;
}
