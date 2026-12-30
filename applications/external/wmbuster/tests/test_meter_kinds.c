/* Host-side tests for meters that send in clear and encrypted under one ID
 * (src/app/meter_kinds.c). Timings are synthetic. */

#include "../src/app/meter_kinds.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

/* Which encrypted telegram the row keeps, and what is said about it. */
static void test_note_encrypted(void) {
    WmbusMeter m;
    memset(&m, 0, sizeof(m));
    m.telegram_count = m.enc_count = 1;
    MeterFrame* f = &m.frames[MeterKindEncrypted];
    check("first one is kept", meter_note_encrypted(&m, false, false));
    check("no key", meter_lock(&m) == MeterLockClosed);
    f->len = 30;
    check("locked updates locked", meter_note_encrypted(&m, false, true));
    check("key does not fit", meter_lock(&m) == MeterLockBad);
    check("opened replaces locked", meter_note_encrypted(&m, true, true));
    check("open", meter_lock(&m) == MeterLockOpen);
    check("locked never wipes one that opened", !meter_note_encrypted(&m, false, true));
    check("still open", meter_lock(&m) == MeterLockOpen);
    check("newest opened wins", meter_note_encrypted(&m, true, true));
    f->len = 0; /* there was no memory for it */
    check("nothing to protect", meter_note_encrypted(&m, false, true));
    check("then it is locked", meter_lock(&m) == MeterLockBad);

    /* Opened in an earlier session only: its key may be gone since. */
    memset(&m, 0, sizeof(m));
    m.telegram_count = m.enc_count = 5;
    m.decrypted_ok = m.have_key = m.restored = true;
    f->len = 30;
    check("a restored one gives way", meter_note_encrypted(&m, false, false));
    check("and the lock closes", meter_lock(&m) == MeterLockClosed);
}

static void test_lock(void) {
    WmbusMeter m;
    memset(&m, 0, sizeof(m));
    m.telegram_count = 3;
    check("clear only", meter_lock(&m) == MeterLockNone && !meter_has_both(&m));
    m.telegram_count = 4;
    m.enc_count = 1;
    check("both", meter_lock(&m) == MeterLockClosed && meter_has_both(&m));
    m.enc_count = 4;
    check("encrypted only: no second page", !meter_has_both(&m) && !meter_has_clear(&m));
}

static bool count_is(uint32_t n, const char* want) {
    char out[METER_COUNT_LEN];
    meter_count_fmt(n, out);
    if(!strcmp(out, want)) return true;
    printf("     got \"%s\", want \"%s\"\n", out, want);
    return false;
}

static void test_count(void) {
    check("count: none", count_is(0, ""));
    check("count: one", count_is(1, "1"));
    check("count: last in full", count_is(999, "999"));
    check("count: thousand", count_is(1000, "1k"));
    check("count: whole thousands only", count_is(1999, "1k") && count_is(2000, "2k"));
    check("count: longest", count_is(99999, "99k"));
    check("count: stops there", count_is(100000, "99k") && count_is(UINT32_MAX, "99k"));
}

static void hear(WmbusMeter* m, MeterKind k, uint32_t ms) {
    m->last_seen_tick = ms;
    meter_gaps_push(&m->gaps[k], ms);
    uint32_t s = meter_interval_estimate(&m->gaps[k]);
    if(s) m->interval_s[k] = s;
}

static bool next_is(const WmbusMeter* m, uint32_t ms, uint32_t interval, uint32_t since) {
    uint32_t i, s;
    meter_next_packet(m, ms, &i, &s);
    if(i == interval && s == since) return true;
    printf("     got %u / %u\n", (unsigned)i, (unsigned)s);
    return false;
}

/* An encrypted telegram every 241 s with one in clear 5 s behind it. */
static void test_next_packet(void) {
    WmbusMeter m;
    memset(&m, 0, sizeof(m));
    uint32_t t = 4294000000u; /* the tick wraps on the way */
    for(int i = 0; i < 6; i++, t += 241000) {
        hear(&m, MeterKindEncrypted, t);
        hear(&m, MeterKindClear, t + 5000);
    }
    t -= 241000; /* the last encrypted one */
    check(
        "pair: both intervals are 241 s, not 5",
        m.interval_s[MeterKindClear] == 241 && m.interval_s[MeterKindEncrypted] == 241);
    check("after the pair: the encrypted one is next", next_is(&m, t + 10000, 241, 10));
    hear(&m, MeterKindEncrypted, t + 241000);
    check("after the encrypted one: clear in 4 s", next_is(&m, t + 242000, 241, 237));
    /* The meter stops sending in clear: never "late" while the other comes. */
    for(int i = 2; i < 6; i++)
        hear(&m, MeterKindEncrypted, t + 241000u * i);
    check(
        "clear stopped: counts to the encrypted one",
        next_is(&m, t + 241000u * 5 + 100000, 241, 100));
    check(
        "all silent: the one heard last is late",
        next_is(&m, t + 241000u * 5 + 2000000, 241, 2000));

    memset(&m, 0, sizeof(m));
    m.last_seen_tick = 1000;
    check("nothing learned", next_is(&m, 31000, 0, 30));
    m.interval_s[MeterKindClear] = 240; /* from meters.csv */
    check("saved interval", next_is(&m, 31000, 240, 30));
}

int main(void) {
    test_note_encrypted();
    test_lock();
    test_count();
    test_next_packet();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all meter_kinds tests passed\n");
    return 0;
}
