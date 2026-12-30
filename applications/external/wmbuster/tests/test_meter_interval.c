/* Host-side tests for the transmit-interval estimator and its formatting
 * (src/app/meter_interval.c). Timings are synthetic. */

#include "../src/app/meter_interval.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

/* Feed packets at the given gaps (ms) from a start tick. */
static uint32_t feed(MeterGaps* g, uint32_t start, const uint32_t* gaps, size_t n) {
    memset(g, 0, sizeof(*g));
    uint32_t t = start;
    meter_gaps_push(g, t);
    for(size_t i = 0; i < n; i++) {
        t += gaps[i];
        meter_gaps_push(g, t);
    }
    return meter_interval_estimate(g);
}

static void test_estimate(void) {
    MeterGaps g;
    memset(&g, 0, sizeof(g));
    check("empty is unknown", meter_interval_estimate(&g) == 0);

    const uint32_t two[] = {30000, 30000};
    check("two gaps are not enough", feed(&g, 0, two, 2) == 0);

    const uint32_t steady[] = {30000, 30000, 30000, 30000};
    check("steady 30 s", feed(&g, 0, steady, 4) == 30);

    const uint32_t jitter[] = {29200, 30800, 30100, 29900, 30400};
    check("jitter +-1 s", feed(&g, 0, jitter, 5) == 30);

    /* Dropped packets double or triple a gap; repeats come <2 s apart. */
    const uint32_t drops[] = {30000, 60000, 30000, 300, 29700, 90000, 30000};
    check("drops and repeats", feed(&g, 0, drops, 7) == 30);
    check("repeat ignored", g.len == 6);

    const uint32_t mostly_drops[] = {240000, 480000, 480000, 240000, 720000};
    check("mostly missed: still 4 min", feed(&g, 0, mostly_drops, 5) == 240);

    /* Two schedules interleaved (e.g. short and long frames): the faster. */
    const uint32_t alt[] = {8000, 52000, 8000, 52000, 8000, 52000};
    check("alternating: the smaller", feed(&g, 0, alt, 6) == 8);

    /* A lone short gap (one stray frame) has no partner: passed over. */
    const uint32_t stray[] = {5000, 120000, 120000, 120000};
    check("lone short gap passed over", feed(&g, 0, stray, 4) == 120);

    const uint32_t chaos[] = {10000, 40000, 100000, 400000};
    check("no steady gap: unknown", feed(&g, 0, chaos, 4) == 0);

    check("tick wraparound", feed(&g, 0xFFFFF000u, steady, 4) == 30);

    /* Ring keeps the newest 8: a meter that switches schedule relearns. */
    const uint32_t switched[] = {
        10000,
        10000,
        10000,
        10000,
        10000,
        10000,
        10000,
        10000,
        60000,
        60000,
        60000,
        60000,
        60000,
        60000,
        60000,
        60000};
    check("schedule change relearned", feed(&g, 0, switched, 16) == 60);
}

static void test_format(void) {
    char b[16];
    meter_interval_fmt(0, b, sizeof(b));
    check("fmt 0 empty", b[0] == 0);
    meter_interval_fmt(8, b, sizeof(b));
    check("fmt 8s", strcmp(b, "~8s") == 0);
    meter_interval_fmt(59, b, sizeof(b));
    check("fmt 59s", strcmp(b, "~59s") == 0);
    meter_interval_fmt(240, b, sizeof(b));
    check("fmt 4m", strcmp(b, "~4m") == 0);
    meter_interval_fmt(899, b, sizeof(b));
    check("fmt 15m", strcmp(b, "~15m") == 0);
    meter_interval_fmt(7200, b, sizeof(b));
    check("fmt 2h", strcmp(b, "~2h") == 0);
    meter_duration_fmt(3 * 86400, b, sizeof(b));
    check("dur 3d", strcmp(b, "3d") == 0);

    meter_countdown_fmt(80, b, sizeof(b));
    check("countdown 1:20", strcmp(b, "1:20") == 0);
    meter_countdown_fmt(5, b, sizeof(b));
    check("countdown 0:05", strcmp(b, "0:05") == 0);
    meter_countdown_fmt(3725, b, sizeof(b));
    check("countdown 1:02:05", strcmp(b, "1:02:05") == 0);
}

static void test_overdue(void) {
    check("unknown never overdue", !meter_overdue(0, 100000));
    check("3 intervals not yet", !meter_overdue(60, 180));
    check("over 3 intervals", meter_overdue(60, 181));
    check("no overflow", meter_overdue(0x80000000u, 0xFFFFFFFFu) == false);
}

int main(void) {
    test_estimate();
    test_format();
    test_overdue();
    if(failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all meter_interval tests passed\n");
    return 0;
}
