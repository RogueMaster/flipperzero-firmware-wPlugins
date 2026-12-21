#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pure-C scan channel gate (Wi-Fi / BLE / STA) preventing late AP:/BLE:/STA:
 * lines and stale *:OK terminators from a Back-aborted scan from leaking into
 * a rapidly re-entered scan. Host-testable with zero Furi OS dependencies. */
typedef struct {
    bool active;
    uint8_t in_flight;
    uint8_t skip_ok;
    uint32_t cancel_tick;
    uint32_t gen;
    uint32_t done_gen;
} G5ScanGate;

void g5_scan_gate_reset(G5ScanGate* gate);
void g5_scan_gate_begin(G5ScanGate* gate, uint32_t now_tick, uint32_t stale_timeout_ticks);
void g5_scan_gate_cancel(G5ScanGate* gate, uint32_t now_tick);
bool g5_scan_gate_accepts_data(const G5ScanGate* gate);
bool g5_scan_gate_on_ok(G5ScanGate* gate, uint32_t now_tick);
void g5_scan_gate_on_error(G5ScanGate* gate, uint32_t now_tick);
bool g5_scan_gate_done_matches(const G5ScanGate* gate);

#ifdef __cplusplus
}
#endif
