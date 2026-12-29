/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <furi.h>
#include "sniff_stream.h"

#define SNIFF_TIMER_HZ 64000000U

typedef struct {
    uint32_t count;
    uint32_t high;
    uint32_t edges;
    uint32_t max_run;
    uint32_t remaining;
    uint32_t dma_flags;
    bool complete;
    bool stopped;
    bool stable;
    bool guards;
    char error[24];
} SniffCaptureStats;

typedef enum {
    SniffStopNone,
    SniffStopRequested,
    SniffStopFull,
    SniffStopError,
} SniffStopReason;
