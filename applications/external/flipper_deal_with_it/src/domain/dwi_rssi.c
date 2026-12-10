#include "include/domain/dwi_rssi.h"

#define SIGNAL_MARGIN_X16 (12 * 16)
#define FLOOR_EMA_DIVISOR 16

void dwi_rssi_gate_init(DwiRssiGate* g) {
    g->floor_x16 = 0;
    g->ready = false;
}

bool dwi_rssi_gate_feed(DwiRssiGate* g, int32_t rssi_x16) {
    if(!g->ready) {
        g->floor_x16 = rssi_x16;
        g->ready = true;
        return false;
    }
    if(rssi_x16 - g->floor_x16 > SIGNAL_MARGIN_X16) {
        return true;
    }
    g->floor_x16 += (rssi_x16 - g->floor_x16) / FLOOR_EMA_DIVISOR;
    return false;
}
