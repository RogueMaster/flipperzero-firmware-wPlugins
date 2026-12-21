#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef bool (*SeaderUhfScanRfOffCommand)(void* context);

static inline bool seader_uhf_scan_confirm_rf_off(
    bool* confirmed,
    SeaderUhfScanRfOffCommand command,
    void* context) {
    if(!confirmed || !command) return false;
    // A previous acknowledgement cannot prove that this shutdown succeeded.
    *confirmed = false;
    for(uint8_t attempt = 0; attempt < 3U; attempt++) {
        if(command(context)) {
            *confirmed = true;
            return true;
        }
    }
    return false;
}
