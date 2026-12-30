/* Host-side tests for the RSSI history ring buffer and sparkline scaling
 * in src/app/rssi_hist.c. Synthetic dBm values only. */

#include "../src/app/rssi_hist.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

/* Push `count` samples -1, -2, -3, ... into a fresh history. */
static void fill(RssiHist* h, int count) {
    memset(h, 0, sizeof(*h));
    for(int i = 1; i <= count; i++)
        rssi_hist_push(h, (int8_t)-i);
}

/* Copied samples are -first, -(first+1), ... in order. */
static int run_from(const int8_t* v, size_t n, int first) {
    for(size_t i = 0; i < n; i++)
        if(v[i] != -(first + (int)i)) return 0;
    return 1;
}

static void test_history(void) {
    RssiHist h;
    int8_t out[RSSI_HIST_LEN];

    memset(&h, 0, sizeof(h));
    check("empty history copies nothing", rssi_hist_copy(&h, out, RSSI_HIST_LEN) == 0);

    fill(&h, 5);
    size_t n = rssi_hist_copy(&h, out, RSSI_HIST_LEN);
    check("partial: count", n == 5);
    check("partial: oldest first", run_from(out, n, 1));

    fill(&h, RSSI_HIST_LEN);
    n = rssi_hist_copy(&h, out, RSSI_HIST_LEN);
    check("full: count", n == RSSI_HIST_LEN);
    check("full: oldest first", run_from(out, n, 1));

    fill(&h, RSSI_HIST_LEN + 5);
    n = rssi_hist_copy(&h, out, RSSI_HIST_LEN);
    check("wrapped: count capped", n == RSSI_HIST_LEN);
    check("wrapped: 5 oldest dropped", run_from(out, n, 6));

    n = rssi_hist_copy(&h, out, 4);
    check("small cap: count", n == 4);
    check("small cap: newest 4", run_from(out, n, RSSI_HIST_LEN + 2));
}

static void test_scale(void) {
    uint8_t y[RSSI_HIST_LEN];

    const int8_t flat[] = {-70, -70, -70, -70};
    rssi_spark_scale(flat, 4, 7, y);
    check("flat: all mid height", y[0] == 3 && y[1] == 3 && y[2] == 3 && y[3] == 3);

    const int8_t wide[] = {-90, -75, -60};
    rssi_spark_scale(wide, 3, 7, y);
    check("wide: min at bottom", y[0] == 0);
    check("wide: middle in middle", y[1] == 3);
    check("wide: max at top", y[2] == 6);

    const int8_t narrow[] = {-70, -69, -68, -67};
    rssi_spark_scale(narrow, 4, 7, y);
    check("narrow: not stretched to the edges", y[0] > 0 && y[3] < 6);
    check("narrow: still rising", y[0] < y[3] && y[0] <= y[1] && y[2] <= y[3]);

    const int8_t extremes[] = {-128, 127};
    rssi_spark_scale(extremes, 2, 7, y);
    check("int8 extremes: bottom and top", y[0] == 0 && y[1] == 6);

    const int8_t one[] = {-80};
    y[0] = 0xFF;
    rssi_spark_scale(one, 1, 7, y);
    check("single sample: mid height", y[0] == 3);

    y[0] = 0xAA;
    rssi_spark_scale(one, 0, 7, y);
    check("n = 0 writes nothing", y[0] == 0xAA);
    rssi_spark_scale(one, 1, 0, y);
    check("height = 0 writes nothing", y[0] == 0xAA);

    rssi_spark_scale(one, 1, 1, y);
    check("height = 1: always 0", y[0] == 0);
}

static void test_finder_hz(void) {
    check("finder: 440 Hz at the floor", rssi_finder_hz(-110) == 440);
    check("finder: clamped below the floor", rssi_finder_hz(-128) == 440);
    check("finder: one octave 24 dB up", rssi_finder_hz(-86) == 880);
    check("finder: two octaves 48 dB up", rssi_finder_hz(-62) == 1760);
    check("finder: 3323 Hz at the ceiling", rssi_finder_hz(-40) == 3323);
    check("finder: clamped above the ceiling", rssi_finder_hz(127) == 3323);
    int rising = 1;
    for(int db = -110; db < -40; db++)
        if(rssi_finder_hz((int8_t)(db + 1)) < rssi_finder_hz((int8_t)db)) rising = 0;
    check("finder: never falls as the signal rises", rising);
    check("finder: 2 dB is a step", rssi_finder_hz(-80) > rssi_finder_hz(-82));
}

int main(void) {
    test_history();
    test_scale();
    test_finder_hz();
    if(failures) {
        printf("%d RSSI history test(s) failed\n", failures);
        return 1;
    }
    printf("all RSSI history tests passed\n");
    return 0;
}
