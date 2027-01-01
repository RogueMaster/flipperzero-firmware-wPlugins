#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "beacon_sweep_types.h"
#include "logger.h"
#include "notifier.h"

typedef struct ScannerEngine ScannerEngine;

typedef struct {
    ScanState state;
    ScanTargetId current_target;
    uint16_t dwell_remaining_sec;
    int8_t live_rssi;
} ScannerStatus;

ScannerEngine* scanner_engine_alloc(
    BeaconStore* store,
    BeaconLogger* logger,
    BeaconNotifier* notifier,
    const BeaconSweepConfig* initial_config);

void scanner_engine_free(ScannerEngine* engine);

void scanner_engine_start(ScannerEngine* engine);
void scanner_engine_pause(ScannerEngine* engine);
void scanner_engine_resume(ScannerEngine* engine);
void scanner_engine_stop(ScannerEngine* engine);

void scanner_engine_set_config(ScannerEngine* engine, const BeaconSweepConfig* config);
void scanner_engine_get_config(ScannerEngine* engine, BeaconSweepConfig* out_config);
void scanner_engine_get_status(ScannerEngine* engine, ScannerStatus* out_status);
