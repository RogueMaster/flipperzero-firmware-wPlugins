#pragma once

#include <furi.h>
#include <furi_hal.h>
#include "uhf_module.h"
#include "uhf_tag_list.h"

#define UHF_WORKER_STACK_SIZE 2 * 1024

typedef enum {
    // Init states
    UHFWorkerStateNone,
    UHFWorkerStateVerify,
    // Main worker states
    UHFWorkerStateDetectSingle,
    UHFWorkerStateDetectMultiple, // inventory into tag_list until stopped
    UHFWorkerStateReadSelected, // full read of the tag set with uhf_worker_set_target
    UHFWorkerStateWriteSingle,
    // Transition
    UHFWorkerStateStop,
} UHFWorkerState;

typedef enum {
    UHFWorkerEventSuccess,
    UHFWorkerEventFail,
    UHFWorkerEventNoTagDetected,
    UHFWorkerEventAborted,
    UHFWorkerEventCardDetected, // a new tag was added to tag_list
} UHFWorkerEvent;

typedef void (*UHFWorkerCallback)(UHFWorkerEvent event, void* ctx);

typedef struct UHFWorker {
    FuriThread* thread;
    M100Module* module;
    UHFWorkerCallback callback;
    volatile UHFWorkerState state;
    UHFTagWrapper* uhf_tag_wrapper;
    UHFTagList* tag_list;
    UHFEpc target;
    void* ctx;
} UHFWorker;

int32_t uhf_worker_task(void* ctx);
UHFWorker* uhf_worker_alloc();
void uhf_worker_change_state(UHFWorker* worker, UHFWorkerState state);
void uhf_worker_set_target(UHFWorker* worker, const UHFEpc* epc);
void uhf_worker_start(
    UHFWorker* uhf_worker,
    UHFWorkerState state,
    UHFWorkerCallback callback,
    void* ctx);
void uhf_worker_stop(UHFWorker* uhf_worker);
void uhf_worker_free(UHFWorker* uhf_worker);
