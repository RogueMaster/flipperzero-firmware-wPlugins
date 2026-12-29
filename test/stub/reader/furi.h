// Just enough of the firmware for hitag2_reader.c. test_reader.c is the timer, the DMA and the tag.
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define MIN(a, b)              ((a) < (b) ? (a) : (b))
#define furi_check(x)          assert(x)
#define FURI_LOG_W(...)        ((void)0)
#define FURI_LOG_D(...)        ((void)0)
#define FuriWaitForever        (0xFFFFFFFFU)
#define FuriMutexTypeNormal    (0)
#define FuriThreadStateStopped (0)
typedef struct {
    int32_t (*run)(void*);
    void* context;
} FuriThread;
typedef int FuriMutex;
typedef struct {
    uint8_t data[1 << 16];
    size_t head, tail;
} FuriStreamBuffer;
void furi_delay_ms(uint32_t ms);
size_t furi_stream_buffer_receive(FuriStreamBuffer* b, void* to, size_t size, uint32_t wait);
size_t furi_stream_buffer_send(FuriStreamBuffer* b, const void* from, size_t size, uint32_t wait);
static inline FuriStreamBuffer* furi_stream_buffer_alloc(size_t size, size_t trigger) {
    (void)size, (void)trigger;
    return calloc(1, sizeof(FuriStreamBuffer));
}
static inline void furi_stream_buffer_free(FuriStreamBuffer* b) {
    free(b);
}
static inline void furi_stream_buffer_reset(FuriStreamBuffer* b) {
    b->head = b->tail = 0;
}
static inline FuriMutex* furi_mutex_alloc(int type) {
    (void)type;
    return calloc(1, 4);
}
static inline void furi_mutex_free(FuriMutex* m) {
    free(m);
}
static inline void furi_mutex_acquire(FuriMutex* m, uint32_t t) {
    (void)t;
    assert(!*m);
    *m = 1;
}
static inline void furi_mutex_release(FuriMutex* m) {
    assert(*m);
    *m = 0;
}
static inline FuriThread*
    furi_thread_alloc_ex(const char* n, uint32_t s, int32_t (*run)(void*), void* c) {
    (void)n, (void)s;
    FuriThread* t = calloc(1, sizeof(*t));
    t->run = run, t->context = c;
    return t;
}
static inline void furi_thread_start(FuriThread* t) {
    t->run(t->context);
}
static inline void furi_thread_join(FuriThread* t) {
    (void)t;
}
static inline int furi_thread_get_state(FuriThread* t) {
    (void)t;
    return FuriThreadStateStopped;
}
static inline void furi_thread_free(FuriThread* t) {
    free(t);
}
static inline size_t memmgr_heap_get_max_free_block(void) {
    return 1 << 20;
}
static inline size_t memmgr_get_free_heap(void) {
    return 1 << 20;
}
