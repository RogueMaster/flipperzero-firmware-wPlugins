#include "rssi_hist.h"

void rssi_hist_push(RssiHist* h, int8_t rssi) {
    h->v[h->head] = rssi;
    h->head = (uint8_t)((h->head + 1) % RSSI_HIST_LEN);
    if(h->len < RSSI_HIST_LEN) h->len++;
}

size_t rssi_hist_copy(const RssiHist* h, int8_t* out, size_t cap) {
    size_t n = h->len < cap ? h->len : cap;
    /* Oldest of the n newest samples sits n slots behind head. */
    size_t start = (h->head + RSSI_HIST_LEN - n) % RSSI_HIST_LEN;
    for(size_t i = 0; i < n; i++)
        out[i] = h->v[(start + i) % RSSI_HIST_LEN];
    return n;
}

void rssi_spark_scale(const int8_t* v, size_t n, uint8_t height, uint8_t* y_out) {
    if(n == 0 || height == 0) return;

    int lo = v[0], hi = v[0];
    for(size_t i = 1; i < n; i++) {
        if(v[i] < lo) lo = v[i];
        if(v[i] > hi) hi = v[i];
    }
    int span = hi - lo;
    if(span < RSSI_SPARK_MIN_SPAN_DB) {
        lo -= (RSSI_SPARK_MIN_SPAN_DB - span) / 2;
        span = RSSI_SPARK_MIN_SPAN_DB;
    }

    /* Rounded (v - lo) * (height - 1) / span; the numerator is never negative. */
    int top = height - 1;
    for(size_t i = 0; i < n; i++) {
        int y = ((v[i] - lo) * top * 2 + span) / (2 * span);
        if(y > top) y = top;
        y_out[i] = (uint8_t)y;
    }
}

uint16_t rssi_finder_hz(int8_t rssi) {
    /* 2^(k/12) x 1000 for one octave; octaves are a shift, so no libm. */
    static const uint16_t semitone_x1000[12] = {
        1000,
        1059,
        1122,
        1189,
        1260,
        1335,
        1414,
        1498,
        1587,
        1682,
        1782,
        1888,
    };
    int db = rssi;
    if(db < RSSI_FINDER_MIN_DBM) db = RSSI_FINDER_MIN_DBM;
    if(db > RSSI_FINDER_MAX_DBM) db = RSSI_FINDER_MAX_DBM;
    int step = (db - RSSI_FINDER_MIN_DBM) / RSSI_FINDER_DB_PER_STEP;
    uint32_t hz = (uint32_t)RSSI_FINDER_BASE_HZ << (step / 12);
    return (uint16_t)((hz * semitone_x1000[step % 12] + 500) / 1000);
}
