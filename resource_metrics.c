#include "resource_metrics.h"

#if defined(SEADER_HOST_TEST) || defined(SEADER_ENABLE_RESOURCE_INSTRUMENTATION)

void seader_resource_metrics_init(
    SeaderResourceMetrics* metrics,
    size_t heap_free,
    size_t stack_free) {
    if(!metrics) return;
    metrics->heap_baseline_free = heap_free;
    metrics->heap_min_free = heap_free;
    metrics->stack_min_free = stack_free;
    metrics->initialized = true;
}

void seader_resource_metrics_observe(
    SeaderResourceMetrics* metrics,
    size_t heap_free,
    size_t stack_free) {
    if(!metrics) return;
    if(!metrics->initialized) {
        seader_resource_metrics_init(metrics, heap_free, stack_free);
        return;
    }
    if(heap_free < metrics->heap_min_free) metrics->heap_min_free = heap_free;
    if(stack_free < metrics->stack_min_free) metrics->stack_min_free = stack_free;
}

#if defined(SEADER_HOST_TEST) || defined(SEADER_ENABLE_RESOURCE_TRANSITION_LOG)
void seader_resource_metrics_observe_max_block(
    SeaderResourceMetrics* metrics,
    size_t max_free_block) {
    if(!metrics) return;
    if(!metrics->max_free_block_initialized || max_free_block < metrics->max_free_block_min) {
        metrics->max_free_block_min = max_free_block;
    }
    metrics->max_free_block_last = max_free_block;
    metrics->max_free_block_initialized = true;
}
#endif

size_t seader_resource_metrics_peak_heap_used(const SeaderResourceMetrics* metrics) {
    if(!metrics || !metrics->initialized ||
       metrics->heap_min_free >= metrics->heap_baseline_free) {
        return 0U;
    }
    return metrics->heap_baseline_free - metrics->heap_min_free;
}

uint32_t seader_resource_fault_record_pack(const SeaderResourceFaultRecord* record) {
    if(!record) return 0U;

    size_t heap_units = record->heap_min_free / 256U;
    size_t stack_units = record->stack_min_free / 16U;
    if(heap_units > 0xFFU) heap_units = 0xFFU;
    if(stack_units > 0xFFU) stack_units = 0xFFU;

    return SEADER_RESOURCE_FAULT_MAGIC | ((uint32_t)(record->fault & 0x0FU) << 20U) |
           ((uint32_t)(record->checkpoint & 0x0FU) << 16U) | ((uint32_t)heap_units << 8U) |
           (uint32_t)stack_units;
}

bool seader_resource_fault_record_unpack(uint32_t packed, SeaderResourceFaultRecord* record) {
    if(!record || (packed & 0xFF000000U) != SEADER_RESOURCE_FAULT_MAGIC) return false;

    record->fault = (uint8_t)((packed >> 20U) & 0x0FU);
    record->checkpoint = (uint8_t)((packed >> 16U) & 0x0FU);
    record->heap_min_free = ((packed >> 8U) & 0xFFU) * 256U;
    record->stack_min_free = (packed & 0xFFU) * 16U;
    return true;
}

#endif
