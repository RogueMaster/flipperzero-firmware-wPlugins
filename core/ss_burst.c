#include "ss_burst.h"

static void start_burst(SsBurst* burst, uint32_t now_ms) {
    burst->active = true;
    burst->explained = false;
    burst->first_ms = now_ms;
    burst->last_ms = now_ms;
}

static bool is_same_burst(const SsBurst* burst, uint32_t now_ms) {
    return burst->active && (now_ms - burst->last_ms) <= SS_BURST_GAP_MS;
}

void ss_burst_reset(SsBurst* burst) {
    start_burst(burst, 0);
    burst->active = false;
}

SsBurstAction ss_burst_update(SsBurst* burst, float rssi_dbm, uint32_t now_ms) {
    if(rssi_dbm > SS_RSSI_SIGNAL_DBM) {
        if(!is_same_burst(burst, now_ms)) start_burst(burst, now_ms);
        burst->last_ms = now_ms;
        return burst->explained ? SsBurstNone : SsBurstSnapshot;
    }

    if(!burst->active || (now_ms - burst->last_ms) < SS_UNRECOGNIZED_WAIT_MS) return SsBurstNone;
    burst->active = false;
    const bool long_enough = (burst->last_ms - burst->first_ms) >= SS_BURST_MIN_MS;
    return (long_enough && !burst->explained) ? SsBurstUnrecognized : SsBurstNone;
}

void ss_burst_decoded(SsBurst* burst, uint32_t now_ms) {
    if(!burst->active) start_burst(burst, now_ms);
    burst->explained = true;
    burst->last_ms = now_ms;
}
