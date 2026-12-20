#include "resource_instrumentation.h"

#ifdef SEADER_ENABLE_RESOURCE_INSTRUMENTATION

#include "resource_metrics.h"

#include <furi.h>
#include <furi/core/memmgr.h>
#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
#include <furi/core/memmgr_heap.h>
#endif
#include <furi_hal.h>
#include <string.h>

#define TAG                           "SeaderRes"
#define SEADER_RESOURCE_CONTEXT_MAGIC 0x53445252U
#ifdef SEADER_ENABLE_RESOURCE_CRASH_HOOK
#define SEADER_VECTOR_COUNT       128U
#define SEADER_VECTOR_HARD_FAULT  3U
#define SEADER_VECTOR_MEM_MANAGE  4U
#define SEADER_VECTOR_BUS_FAULT   5U
#define SEADER_VECTOR_USAGE_FAULT 6U
#endif

volatile SeaderResourceCrashContext seader_resource_crash_context;
static SeaderResourceMetrics seader_resource_metrics;
#ifdef SEADER_ENABLE_RESOURCE_CRASH_HOOK
static uint32_t seader_resource_original_vtor;
static uint32_t seader_resource_vector_table[SEADER_VECTOR_COUNT] __attribute__((aligned(512)));

static void seader_resource_fault_capture(uint8_t fault) {
    const SeaderResourceFaultRecord record = {
        .fault = fault,
        .checkpoint = (uint8_t)seader_resource_crash_context.checkpoint,
        .heap_min_free = seader_resource_crash_context.heap_min_free,
        .stack_min_free = seader_resource_crash_context.stack_min_free,
    };
    /* BKP19 is outside the firmware-owned backup-register range (BKP0..BKP7). */
    RTC->BKP19R = seader_resource_fault_record_pack(&record);
    __DSB();
    NVIC_SystemReset();
    __builtin_unreachable();
}

static void seader_resource_hard_fault(void) {
    seader_resource_fault_capture(1U);
}

static void seader_resource_mem_manage(void) {
    seader_resource_fault_capture(2U);
}

static void seader_resource_bus_fault(void) {
    seader_resource_fault_capture(3U);
}

static void seader_resource_usage_fault(void) {
    seader_resource_fault_capture(4U);
}

static void seader_resource_fault_hooks_install(void) {
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();

    seader_resource_original_vtor = SCB->VTOR;
    const size_t interrupt_count = 16U + 32U * ((SCnSCB->ICTR & 0x0FU) + 1U);
    const size_t vector_count = interrupt_count < SEADER_VECTOR_COUNT ? interrupt_count :
                                                                        SEADER_VECTOR_COUNT;
    memcpy(
        seader_resource_vector_table,
        (const void*)(uintptr_t)seader_resource_original_vtor,
        vector_count * sizeof(seader_resource_vector_table[0]));
    seader_resource_vector_table[SEADER_VECTOR_HARD_FAULT] =
        (uint32_t)(uintptr_t)seader_resource_hard_fault;
    seader_resource_vector_table[SEADER_VECTOR_MEM_MANAGE] =
        (uint32_t)(uintptr_t)seader_resource_mem_manage;
    seader_resource_vector_table[SEADER_VECTOR_BUS_FAULT] =
        (uint32_t)(uintptr_t)seader_resource_bus_fault;
    seader_resource_vector_table[SEADER_VECTOR_USAGE_FAULT] =
        (uint32_t)(uintptr_t)seader_resource_usage_fault;
    SCB->VTOR = (uint32_t)(uintptr_t)seader_resource_vector_table;
    __DSB();
    __ISB();

    if(!primask) __enable_irq();
}

static void seader_resource_fault_hooks_uninstall(void) {
    if(!seader_resource_original_vtor ||
       SCB->VTOR != (uint32_t)(uintptr_t)seader_resource_vector_table) {
        return;
    }

    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    SCB->VTOR = seader_resource_original_vtor;
    __DSB();
    __ISB();
    if(!primask) __enable_irq();
    seader_resource_original_vtor = 0U;
}
#endif

void seader_resource_instrumentation_init(void) {
    SeaderResourceFaultRecord previous_fault = {0};
    const uint32_t previous_packed = RTC->BKP19R;
    if(seader_resource_fault_record_unpack(previous_packed, &previous_fault)) {
        FURI_LOG_E(
            TAG,
            "previous fault=%u cp=%u heap_min~%u stack_min~%u",
            previous_fault.fault,
            previous_fault.checkpoint,
            previous_fault.heap_min_free,
            previous_fault.stack_min_free);
        RTC->BKP19R = 0U;
    }

    const uint32_t heap_free = memmgr_get_free_heap();
    const uint32_t stack_free = furi_thread_get_stack_space(furi_thread_get_current_id());

    seader_resource_metrics_init(&seader_resource_metrics, heap_free, stack_free);
    seader_resource_crash_context.magic = SEADER_RESOURCE_CONTEXT_MAGIC;
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointAppStart);
#ifdef SEADER_ENABLE_RESOURCE_CRASH_HOOK
    seader_resource_fault_hooks_install();
#endif
}

void seader_resource_instrumentation_deinit(void) {
#ifdef SEADER_ENABLE_RESOURCE_CRASH_HOOK
    seader_resource_fault_hooks_uninstall();
#endif
}

void seader_resource_instrumentation_checkpoint(SeaderResourceCheckpoint checkpoint) {
    /* Preserve the last boundary even if a later measurement faults. */
    seader_resource_crash_context.checkpoint = checkpoint;

    const uint32_t heap_free = memmgr_get_free_heap();
    const uint32_t heap_min_free = memmgr_get_minimum_free_heap();
    const uint32_t stack_free = furi_thread_get_stack_space(furi_thread_get_current_id());

    seader_resource_metrics_observe(&seader_resource_metrics, heap_free, stack_free);
#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
    const size_t max_free_block = memmgr_heap_get_max_free_block();
    seader_resource_metrics_observe_max_block(&seader_resource_metrics, max_free_block);
    FURI_LOG_I(
        TAG,
        "cp=%u free=%lu max_block=%lu max_block_min=%lu heap_min=%lu stack_min=%lu",
        (unsigned)checkpoint,
        (unsigned long)heap_free,
        (unsigned long)max_free_block,
        (unsigned long)seader_resource_metrics.max_free_block_min,
        (unsigned long)heap_min_free,
        (unsigned long)seader_resource_metrics.stack_min_free);
#endif
    seader_resource_crash_context.heap_free = heap_free;
    seader_resource_crash_context.heap_min_free = heap_min_free;
    seader_resource_crash_context.stack_min_free = seader_resource_metrics.stack_min_free;
}

void seader_resource_instrumentation_report(void) {
    FURI_LOG_I(
        TAG,
        "peak_heap=%lu heap_min=%lu stack_min=%lu last_cp=%lu",
        (unsigned long)seader_resource_metrics_peak_heap_used(&seader_resource_metrics),
        (unsigned long)seader_resource_crash_context.heap_min_free,
        (unsigned long)seader_resource_metrics.stack_min_free,
        (unsigned long)seader_resource_crash_context.checkpoint);
}

#endif
