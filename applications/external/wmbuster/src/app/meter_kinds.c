#include "meter_kinds.h"

#include <stdio.h>

bool meter_note_encrypted(WmbusMeter* m, bool decrypted, bool key_found) {
    m->have_key = key_found;
    if(!decrypted && m->opened && m->frames[MeterKindEncrypted].len) return false;
    m->decrypted_ok = m->opened = decrypted;
    return true;
}

void meter_count_fmt(uint32_t n, char out[METER_COUNT_LEN]) {
    if(n > 99999) n = 99999;
    if(n == 0)
        out[0] = 0;
    else if(n < 1000)
        snprintf(out, METER_COUNT_LEN, "%u", (unsigned)n);
    else
        snprintf(out, METER_COUNT_LEN, "%uk", (unsigned)(n / 1000));
}

bool meter_has_both(const WmbusMeter* m) {
    return m->enc_count && meter_has_clear(m);
}

MeterLock meter_lock(const WmbusMeter* m) {
    if(!m->enc_count) return MeterLockNone;
    if(m->decrypted_ok) return MeterLockOpen;
    return m->have_key ? MeterLockBad : MeterLockClosed;
}

void meter_next_packet(
    const WmbusMeter* m,
    uint32_t now_ms,
    uint32_t* interval_s,
    uint32_t* since_s) {
    *interval_s = 0;
    *since_s = (now_ms - m->last_seen_tick) / 1000;
    int32_t best = 0;
    for(int k = 0; k < MeterKind_Count; k++) {
        if(!m->interval_s[k] || !m->gaps[k].have_last) continue;
        uint32_t since = (now_ms - m->gaps[k].last_ms) / 1000;
        int32_t left = (int32_t)(m->interval_s[k] - since);
        /* An upcoming packet beats an overdue one; then the nearer to now.
         * One that is a little late (the countdown says "due") still
         * counts as upcoming. */
        int32_t slack = (int32_t)meter_due_slack(m->interval_s[k]);
        bool ok = left >= -slack;
        bool best_ok = *interval_s && best >= -(int32_t)meter_due_slack(*interval_s);
        bool better = !*interval_s || (ok != best_ok ? ok : ok ? left < best : left > best);
        if(better) {
            best = left;
            *interval_s = m->interval_s[k];
            *since_s = since;
        }
    }
    /* Restored from meters.csv: the saved interval is all there is. */
    if(!*interval_s)
        *interval_s = m->interval_s[MeterKindClear] ? m->interval_s[MeterKindClear] :
                                                      m->interval_s[MeterKindEncrypted];
}
