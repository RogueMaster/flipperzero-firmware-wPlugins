#pragma once
/* Single-threaded stand-ins for the scan plugin host test: the worker runs inside
   furi_thread_start and an empty queue read advances virtual time. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define FURI_LOG_I(...)     ((void)0)
#define RECORD_STORAGE      "storage"
#define RECORD_NOTIFICATION "notification"

size_t memmgr_heap_get_max_free_block(void);
uint32_t furi_get_tick(void);
void furi_delay_ms(uint32_t ms);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __enable_irq(void);

typedef enum {
    FuriStatusOk = 0,
    FuriStatusErrorTimeout = -2,
} FuriStatus;

typedef struct FuriMessageQueue FuriMessageQueue;
FuriMessageQueue* furi_message_queue_alloc(uint32_t count, uint32_t size);
void furi_message_queue_free(FuriMessageQueue* queue);
FuriStatus furi_message_queue_put(FuriMessageQueue* queue, const void* item, uint32_t timeout);
FuriStatus furi_message_queue_get(FuriMessageQueue* queue, void* item, uint32_t timeout);
FuriStatus furi_message_queue_reset(FuriMessageQueue* queue);

typedef struct FuriThread FuriThread;
typedef int32_t (*FuriThreadCallback)(void* context);
FuriThread* furi_thread_alloc_ex(
    const char* name,
    uint32_t stack_size,
    FuriThreadCallback callback,
    void* context);
void furi_thread_start(FuriThread* thread);
bool furi_thread_join(FuriThread* thread);
void furi_thread_free(FuriThread* thread);

void* furi_record_open(const char* name);
void furi_record_close(const char* name);
