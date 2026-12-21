#include "scan_gate.h"

#include <string.h>

void g5_scan_gate_reset(G5ScanGate* gate) {
    if(!gate) return;
    memset(gate, 0, sizeof(*gate));
}

void g5_scan_gate_begin(G5ScanGate* gate, uint32_t now_tick, uint32_t stale_timeout_ticks) {
    if(!gate) return;
    if(gate->skip_ok > 0 && stale_timeout_ticks > 0 &&
       (uint32_t)(now_tick - gate->cancel_tick) >= stale_timeout_ticks) {
        gate->skip_ok = 0;
        gate->in_flight = 0;
    }
    if(gate->active) {
        gate->skip_ok = gate->in_flight;
        gate->cancel_tick = now_tick;
    }
    gate->gen++;
    if(gate->gen == 0) gate->gen = 1;
    gate->active = true;
    if(gate->in_flight < UINT8_MAX) gate->in_flight++;
}

void g5_scan_gate_cancel(G5ScanGate* gate, uint32_t now_tick) {
    if(!gate || !gate->active) return;
    gate->active = false;
    gate->skip_ok = gate->in_flight;
    gate->cancel_tick = now_tick;
}

bool g5_scan_gate_accepts_data(const G5ScanGate* gate) {
    return gate && gate->active && gate->skip_ok == 0;
}

bool g5_scan_gate_on_ok(G5ScanGate* gate, uint32_t now_tick) {
    if(!gate) return false;
    if(gate->in_flight > 0) gate->in_flight--;
    if(gate->skip_ok > 0) {
        gate->skip_ok--;
        gate->cancel_tick = now_tick; /* refresh stale window while draining queued scans */
        return false;
    }
    if(!gate->active) return false;
    gate->active = false;
    gate->done_gen = gate->gen;
    return true;
}

void g5_scan_gate_on_error(G5ScanGate* gate, uint32_t now_tick) {
    if(!gate) return;
    if(gate->in_flight > 0) gate->in_flight--;
    if(gate->skip_ok > 0) {
        gate->skip_ok--;
        gate->cancel_tick = now_tick;
    } else {
        gate->active = false;
    }
}

bool g5_scan_gate_done_matches(const G5ScanGate* gate) {
    return gate && !gate->active && gate->gen != 0 && gate->done_gen == gate->gen;
}
