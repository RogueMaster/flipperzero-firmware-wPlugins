#include "meter_kinds.h"

#include <string.h>

bool wmbus_text_has_reading(const char* text) {
    if(!text[0]) return false;
    /* The texts without values: wmbus_app.c (ELL), driver.c (hex dumps) and
     * wmbus_compact.c (wmbus_compact_render_fail). */
    static const char* const no_reading[] = {
        "Bad ELL frame",
        "Status  proprietary",
        "Status  no decoder",
        "Status  wait full frame",
        "Status  CRC mismatch",
        "Status  malformed"};
    for(size_t i = 0; i < sizeof(no_reading) / sizeof(no_reading[0]); i++)
        if(strstr(text, no_reading[i])) return false;
    return true;
}

static int rank(bool encrypted, bool decrypted, const char* text) {
    if(encrypted && !decrypted) return 0;
    if(!wmbus_text_has_reading(text)) return 1;
    return encrypted ? 2 : 3;
}

bool meter_takes_row(const WmbusMeter* m, MeterKind kind, bool decrypted, const char* text) {
    if(!meter_text(m)[0]) return true;
    bool enc = kind == MeterKindEncrypted;
    int now = rank(m->encrypted, m->decrypted_ok, meter_text(m));
    int next = rank(enc, decrypted, text);
    if(enc == m->encrypted) return next > 0 || now < 2;
    return next >= now;
}

bool meter_has_both(const WmbusMeter* m) {
    return m->enc.heard && !m->encrypted;
}

MeterLock meter_lock(const WmbusMeter* m) {
    if(!m->enc.heard) return MeterLockNone;
    if(m->enc.decrypted_ok) return MeterLockOpen;
    return m->enc.have_key ? MeterLockBad : MeterLockClosed;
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
