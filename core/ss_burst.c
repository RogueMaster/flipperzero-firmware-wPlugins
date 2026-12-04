#include "ss_burst.h"

static void start_burst(SsBurst* burst, uint32_t now_ms) {
    burst->active = true;
    burst->explained = false;
    burst->first_ms = now_ms;
    burst->last_ms = now_ms;
}

static bool is_same_burst(const SsBurst* burst, uint32_t now_ms) {
    const uint32_t longest_gap_ms = burst->explained ? SS_UNRECOGNIZED_WAIT_MS : SS_BURST_GAP_MS;
    return burst->active && (now_ms - burst->last_ms) <= longest_gap_ms;
}

static bool is_unrecognized(const SsBurst* burst) {
    return burst->active && !burst->explained &&
           (burst->last_ms - burst->first_ms) >= SS_BURST_MIN_MS;
}

void ss_burst_reset(SsBurst* burst) {
    start_burst(burst, 0);
    burst->active = false;
}

SsBurstAction ss_burst_update(SsBurst* burst, float rssi_dbm, uint32_t now_ms) {
    if(rssi_dbm > SS_RSSI_SIGNAL_DBM) {
        if(!is_same_burst(burst, now_ms)) {
            const bool previous_unrecognized = is_unrecognized(burst);
            start_burst(burst, now_ms);
            if(previous_unrecognized) return SsBurstUnrecognized;
        }
        burst->last_ms = now_ms;
        return burst->explained ? SsBurstNone : SsBurstSnapshot;
    }

    if(!burst->active || (now_ms - burst->last_ms) < SS_UNRECOGNIZED_WAIT_MS) return SsBurstNone;
    const bool unrecognized = is_unrecognized(burst);
    burst->active = false;
    return unrecognized ? SsBurstUnrecognized : SsBurstNone;
}

void ss_burst_decoded(SsBurst* burst, uint32_t now_ms) {
    if(!burst->active) start_burst(burst, now_ms);
    burst->explained = true;
    burst->last_ms = now_ms;
}
