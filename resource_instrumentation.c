#include "resource_instrumentation.h"

#ifdef SEADER_ENABLE_RESOURCE_INSTRUMENTATION

#include "resource_metrics.h"

#include <furi.h>
#include <furi/core/memmgr.h>
#include <furi_hal.h>
#include <string.h>

#define TAG "SeaderRes"
#define SEADER_RESOURCE_CONTEXT_MAGIC 0x53445252U
#define SEADER_RESOURCE_RTC_REGISTER  ((FuriHalRtcRegister)3U)
#define SEADER_VECTOR_COUNT           128U
#define SEADER_VECTOR_HARD_FAULT      3U
#define SEADER_VECTOR_MEM_MANAGE      4U
#define SEADER_VECTOR_BUS_FAULT       5U
#define SEADER_VECTOR_USAGE_FAULT     6U

volatile SeaderResourceCrashContext seader_resource_crash_context;
static SeaderResourceMetrics seader_resource_metrics;
static uint32_t seader_resource_original_vtor;
static uint32_t seader_resource_vector_table[SEADER_VECTOR_COUNT] __attribute__((aligned(512)));

typedef void (*SeaderFaultHandler)(void);

static void seader_resource_fault_capture(uint8_t fault, uint32_t vector_index) {
    const SeaderResourceFaultRecord record = {
        .fault = fault,
        .checkpoint = (uint8_t)seader_resource_crash_context.checkpoint,
        .heap_min_free = seader_resource_crash_context.heap_min_free,
        .stack_min_free = seader_resource_crash_context.stack_min_free,
    };
    furi_hal_rtc_set_register(
        SEADER_RESOURCE_RTC_REGISTER, seader_resource_fault_record_pack(&record));

    const uint32_t original =
        ((const uint32_t*)(uintptr_t)seader_resource_original_vtor)[vector_index];
    ((SeaderFaultHandler)(uintptr_t)original)();
    __builtin_unreachable();
}

static void seader_resource_hard_fault(void) {
    seader_resource_fault_capture(1U, SEADER_VECTOR_HARD_FAULT);
}

static void seader_resource_mem_manage(void) {
    seader_resource_fault_capture(2U, SEADER_VECTOR_MEM_MANAGE);
}

static void seader_resource_bus_fault(void) {
    seader_resource_fault_capture(3U, SEADER_VECTOR_BUS_FAULT);
}

static void seader_resource_usage_fault(void) {
    seader_resource_fault_capture(4U, SEADER_VECTOR_USAGE_FAULT);
}

static void seader_resource_fault_hooks_install(void) {
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();

    seader_resource_original_vtor = SCB->VTOR;
    const size_t interrupt_count = 16U + 32U * ((SCnSCB->ICTR & 0x0FU) + 1U);
    const size_t vector_count =
        interrupt_count < SEADER_VECTOR_COUNT ? interrupt_count : SEADER_VECTOR_COUNT;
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

void seader_resource_instrumentation_init(void) {
    SeaderResourceFaultRecord previous_fault = {0};
    const uint32_t previous_packed = furi_hal_rtc_get_register(SEADER_RESOURCE_RTC_REGISTER);
    if(seader_resource_fault_record_unpack(previous_packed, &previous_fault)) {
        FURI_LOG_E(
            TAG,
            "previous fault=%u cp=%u heap_min~%u stack_min~%u",
            previous_fault.fault,
            previous_fault.checkpoint,
            previous_fault.heap_min_free,
            previous_fault.stack_min_free);
        furi_hal_rtc_set_register(SEADER_RESOURCE_RTC_REGISTER, 0U);
    }

    const uint32_t heap_free = memmgr_get_free_heap();
    const uint32_t stack_free = furi_thread_get_stack_space(furi_thread_get_current_id());

    seader_resource_metrics_init(&seader_resource_metrics, heap_free, stack_free);
    seader_resource_crash_context.magic = SEADER_RESOURCE_CONTEXT_MAGIC;
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointAppStart);
    seader_resource_fault_hooks_install();
}

void seader_resource_instrumentation_deinit(void) {
    seader_resource_fault_hooks_uninstall();
}

void seader_resource_instrumentation_checkpoint(SeaderResourceCheckpoint checkpoint) {
    /* Preserve the last boundary even if a later measurement faults. */
    seader_resource_crash_context.checkpoint = checkpoint;

    const uint32_t heap_free = memmgr_get_free_heap();
    const uint32_t heap_min_free = memmgr_get_minimum_free_heap();
    const uint32_t stack_free = furi_thread_get_stack_space(furi_thread_get_current_id());

    seader_resource_metrics_observe(&seader_resource_metrics, heap_free, stack_free);
    seader_resource_crash_context.heap_free = heap_free;
    seader_resource_crash_context.heap_min_free = heap_min_free;
    seader_resource_crash_context.stack_min_free = stack_free;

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
