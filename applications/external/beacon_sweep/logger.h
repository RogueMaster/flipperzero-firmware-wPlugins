#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "beacon_sweep_types.h"

typedef struct BeaconLogger BeaconLogger;

BeaconLogger* beacon_logger_alloc(void);
void beacon_logger_free(BeaconLogger* logger);

/**
 * Enable or disable SD card CSV logging.
 * Opening creates /ext/apps_data/beacon_sweep/log_YYYYMMDD_HHMMSS.csv with header.
 * Disabling safely flushes and closes the active log file.
 */
bool beacon_logger_set_enabled(BeaconLogger* logger, bool enabled);

/**
 * Check if a log file is currently open and ready.
 */
bool beacon_logger_is_active(BeaconLogger* logger);

/**
 * Append a finding row to the CSV log and sync safely.
 */
bool beacon_logger_log_finding(BeaconLogger* logger, const BeaconFinding* finding);

/**
 * Flush and close the current log file safely.
 */
void beacon_logger_close(BeaconLogger* logger);
