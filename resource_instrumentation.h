#pragma once

#include <stdint.h>

typedef enum {
    SeaderResourceCheckpointAppStart = 1,
    SeaderResourceCheckpointAppReady,
    SeaderResourceCheckpointWorkerStart,
    SeaderResourceCheckpointWorkerStop,
    SeaderResourceCheckpointUhfLoad,
    SeaderResourceCheckpointUhfReady,
    SeaderResourceCheckpointUhfUnload,
    SeaderResourceCheckpointAppStop,
    SeaderResourceCheckpointSamReady,
    SeaderResourceCheckpointHfLoad,
    SeaderResourceCheckpointHfUnload,
    SeaderResourceCheckpointReadBegin,
    SeaderResourceCheckpointReadEnd,
    SeaderResourceCheckpointRelockDone,
    SeaderResourceCheckpointReaderTransition,
} SeaderResourceCheckpoint;

#ifdef SEADER_ENABLE_RESOURCE_INSTRUMENTATION

typedef struct {
    uint32_t magic;
    uint32_t checkpoint;
    uint32_t heap_free;
    uint32_t heap_min_free;
    uint32_t stack_min_free;
} SeaderResourceCrashContext;

extern volatile SeaderResourceCrashContext seader_resource_crash_context;

void seader_resource_instrumentation_init(void);
void seader_resource_instrumentation_deinit(void);
void seader_resource_instrumentation_checkpoint(SeaderResourceCheckpoint checkpoint);
void seader_resource_instrumentation_report(void);

#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
static inline void
    seader_resource_instrumentation_transition(SeaderResourceCheckpoint checkpoint) {
    seader_resource_instrumentation_checkpoint(checkpoint);
}
#else
static inline void
    seader_resource_instrumentation_transition(SeaderResourceCheckpoint checkpoint) {
    (void)checkpoint;
}
#endif

#else

static inline void seader_resource_instrumentation_init(void) {
}

static inline void seader_resource_instrumentation_deinit(void) {
}

static inline void
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpoint checkpoint) {
    (void)checkpoint;
}

static inline void seader_resource_instrumentation_report(void) {
}

static inline void
    seader_resource_instrumentation_transition(SeaderResourceCheckpoint checkpoint) {
    (void)checkpoint;
}

#endif
