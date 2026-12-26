#pragma once

#include <gui/canvas.h>

// The signal strength the bar covers, in dBm. The limit stays inside it
#define RADIO_SCANNER_DBM_MIN (-110)
#define RADIO_SCANNER_DBM_MAX (-30)

void radio_scanner_draw(Canvas* canvas, uint32_t frequency, float rssi, float limit, bool scanning);
