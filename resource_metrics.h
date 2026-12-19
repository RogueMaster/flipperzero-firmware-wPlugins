#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_RESOURCE_FAULT_MAGIC 0xD7000000U

typedef struct {
    uint8_t fault;
    uint8_t checkpoint;
    size_t heap_min_free;
    size_t stack_min_free;
} SeaderResourceFaultRecord;

typedef struct {
    size_t heap_baseline_free;
    size_t heap_min_free;
    size_t stack_min_free;
    bool initialized;
} SeaderResourceMetrics;

void seader_resource_metrics_init(
    SeaderResourceMetrics* metrics,
    size_t heap_free,
    size_t stack_free);
void seader_resource_metrics_observe(
    SeaderResourceMetrics* metrics,
    size_t heap_free,
    size_t stack_free);
size_t seader_resource_metrics_peak_heap_used(const SeaderResourceMetrics* metrics);
uint32_t seader_resource_fault_record_pack(const SeaderResourceFaultRecord* record);
bool seader_resource_fault_record_unpack(uint32_t packed, SeaderResourceFaultRecord* record);

