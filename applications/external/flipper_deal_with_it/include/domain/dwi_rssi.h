#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int32_t floor_x16;
    bool ready;
} DwiRssiGate;

void dwi_rssi_gate_init(DwiRssiGate* g);

/* True when the reading (dBm times 16) is more than 12 dB above the noise floor. The first
 * reading only seeds the floor. The floor follows readings that are not signals, slowly, and
 * never moves while a signal is present. */
bool dwi_rssi_gate_feed(DwiRssiGate* g, int32_t rssi_x16);
