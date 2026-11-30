#pragma once

#include <furi.h>

#include "record.h"

typedef struct FlipperLogStats FlipperLogStats;

typedef struct {
    uint32_t lines;
    uint32_t counts[FlipperLogRecordTypeCount];
    uint32_t boots;
    uint32_t last_line_tick;
    uint32_t heartbeat_interval;
    uint32_t free_ram;
    uint32_t last_uptime;
    bool has_free_ram;
    bool has_uptime;
} FlipperLogStatsSnapshot;

FlipperLogStats* flipperlog_stats_alloc(void);
void flipperlog_stats_free(FlipperLogStats* stats);

void flipperlog_stats_reset(FlipperLogStats* stats);
void flipperlog_stats_add(FlipperLogStats* stats, const FlipperLogRecord* record);
void flipperlog_stats_get(FlipperLogStats* stats, FlipperLogStatsSnapshot* snapshot);
