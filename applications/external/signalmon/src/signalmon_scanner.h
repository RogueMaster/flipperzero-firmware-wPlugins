#pragma once

#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SignalmonScanner SignalmonScanner;

typedef enum {
    SignalmonScannerEventNone = 0,
    SignalmonScannerEventDetected,
    SignalmonScannerEventUnsupported,
    SignalmonScannerEventUnidentified,
    SignalmonScannerEventUnavailable,
} SignalmonScannerEvent;

SignalmonScanner* signalmon_scanner_alloc(void);
void signalmon_scanner_free(SignalmonScanner* scanner);

/* Start receive-only hardware scanning for the given category.
 * For Sub-GHz, freq_hz must be a valid region/hardware frequency.
 * Returns true if started, false if hardware is unavailable or freq invalid.
 * PRIVACY: Computes only a one-way ephemeral 32-bit game hash in RAM.
 *          Never stores or logs raw UIDs, card contents, IR timings, or replayable signals. */
bool signalmon_scanner_start(
    SignalmonScanner* scanner,
    SignalmonCategory category,
    uint32_t freq_hz,
    const char** error_out);

/* Poll from main UI loop (non-blocking). Resets event after returning it. */
SignalmonScannerEvent signalmon_scanner_poll(SignalmonScanner* scanner);

/* Retrieve and clear the one-way 32-bit ephemeral hash for the latest Detected event. */
uint32_t signalmon_scanner_take_hash(SignalmonScanner* scanner);

/* Stop active scanner and release hardware cleanly. */
void signalmon_scanner_stop(SignalmonScanner* scanner);

/* Check if hardware is currently scanning. */
bool signalmon_scanner_is_active(const SignalmonScanner* scanner);

#ifdef __cplusplus
}
#endif
