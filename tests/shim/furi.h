#pragma once
// Just enough of the Flipper's API to run the app's reader code on a computer. Time is
// simulated, so nothing here really waits.

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT_OF(x) (sizeof(x) / sizeof(x[0]))
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#define UNUSED(x)   (void)(x)

#define furi_assert(...)   assert(FURI_FIRST(__VA_ARGS__, 0))
#define furi_check(...)    assert(FURI_FIRST(__VA_ARGS__, 0))
#define FURI_FIRST(x, ...) (x)
#define FuriWaitForever    0xFFFFFFFFU

uint32_t furi_get_tick(void);
static inline uint32_t furi_ms_to_ticks(uint32_t ms) {
    return ms;
}

typedef enum {
    FuriStatusOk
} FuriStatus;
typedef enum {
    FuriMutexTypeNormal
} FuriMutexType;
// Checks that a mutex is never taken twice or left locked
typedef struct {
    bool locked;
} FuriMutex;
FuriMutex* furi_mutex_alloc(FuriMutexType type);
void furi_mutex_free(FuriMutex* mutex);
FuriStatus furi_mutex_acquire(FuriMutex* mutex, uint32_t timeout);
FuriStatus furi_mutex_release(FuriMutex* mutex);

// The simulated module's replies
typedef struct FuriStreamBuffer FuriStreamBuffer;
void furi_stream_buffer_reset(FuriStreamBuffer* stream);
size_t
    furi_stream_buffer_receive(FuriStreamBuffer* stream, void* data, size_t size, uint32_t timeout);

// A thread runs to its end as soon as it is started
typedef int32_t (*FuriThreadCallback)(void* ctx);
typedef enum {
    FuriThreadStateStopped,
    FuriThreadStateRunning,
} FuriThreadState;
typedef struct {
    FuriThreadCallback callback;
    void* ctx;
} FuriThread;
FuriThread*
    furi_thread_alloc_ex(const char* name, uint32_t stack, FuriThreadCallback cb, void* ctx);
void furi_thread_free(FuriThread* thread);
void furi_thread_start(FuriThread* thread);
void furi_thread_join(FuriThread* thread);
FuriThreadState furi_thread_get_state(FuriThread* thread);

typedef struct {
    char text[1024];
} FuriString;
FuriString* furi_string_alloc(void);
FuriString* furi_string_alloc_set(const char* text);
FuriString* furi_string_alloc_printf(const char* format, ...);
void furi_string_free(FuriString* string);
const char* furi_string_get_cstr(const FuriString* string);
size_t furi_string_size(const FuriString* string);
bool furi_string_empty(const FuriString* string);
void furi_string_reset(FuriString* string);
int furi_string_cmp_str(const FuriString* string, const char* text);
bool furi_string_end_with(const FuriString* string, const char* end);
int furi_string_printf(FuriString* string, const char* format, ...);
int furi_string_cat_printf(FuriString* string, const char* format, ...);
void furi_string_cat_str(FuriString* string, const char* text);
void furi_shim_string_set(FuriString* string, const char* text);
#define furi_string_set(string, other) \
    furi_shim_string_set(              \
        string,                        \
        _Generic((other), FuriString *: ((FuriString*)(other))->text, default: (const char*)(other)))

void* furi_record_open(const char* name);
void furi_record_close(const char* name);
