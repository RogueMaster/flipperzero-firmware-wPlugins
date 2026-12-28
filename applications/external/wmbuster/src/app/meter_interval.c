#include "meter_interval.h"

#include <stdio.h>

void meter_gaps_push(MeterGaps* g, uint32_t now_ms) {
    if(!g->have_last) {
        g->have_last = true;
        g->last_ms = now_ms;
        return;
    }
    uint32_t gap = now_ms - g->last_ms;
    if(gap < INTERVAL_REPEAT_MS) return;
    g->last_ms = now_ms;
    uint32_t s = (gap + 500) / 1000;
    g->gap_s[g->head] = (uint16_t)(s > 0xFFFF ? 0xFFFF : s);
    g->head = (uint8_t)((g->head + 1) % METER_GAPS_LEN);
    if(g->len < METER_GAPS_LEN) g->len++;
}

/* b is within 15 % above a (a <= b). */
static bool close_to(uint32_t a, uint32_t b) {
    return (uint64_t)b * 100 <= (uint64_t)a * 115;
}

uint32_t meter_interval_estimate(const MeterGaps* g) {
    if(g->len < INTERVAL_MIN_GAPS) return 0;
    uint32_t v[METER_GAPS_LEN];
    size_t n = g->len;
    for(size_t i = 0; i < n; i++)
        v[i] = g->gap_s[i];
    /* Insertion sort: at most 8 values. */
    for(size_t i = 1; i < n; i++) {
        uint32_t x = v[i];
        size_t j = i;
        while(j > 0 && v[j - 1] > x) {
            v[j] = v[j - 1];
            j--;
        }
        v[j] = x;
    }
    /* Smallest gap with a neighbour close above it: the steady base. A
     * lone short gap (a frame from another schedule) is passed over. */
    for(size_t i = 0; i + 1 < n; i++) {
        if(!close_to(v[i], v[i + 1])) continue;
        size_t k = i + 1;
        while(k < n && close_to(v[i], v[k]))
            k++;
        /* Median of v[i..k). */
        size_t c = k - i;
        uint32_t med = (c % 2) ? v[i + c / 2] : (v[i + c / 2 - 1] + v[i + c / 2] + 1) / 2;
        return med ? med : 1;
    }
    return 0;
}

void meter_duration_fmt(uint32_t sec, char* buf, size_t cap) {
    if(sec < 60)
        snprintf(buf, cap, "%lus", (unsigned long)sec);
    else if(sec < 3600)
        snprintf(buf, cap, "%lum", (unsigned long)((sec + 30) / 60));
    else if(sec < 2 * 86400)
        snprintf(buf, cap, "%luh", (unsigned long)((sec + 1800) / 3600));
    else
        snprintf(buf, cap, "%lud", (unsigned long)((sec + 43200) / 86400));
}

void meter_interval_fmt(uint32_t sec, char* buf, size_t cap) {
    if(cap == 0) return;
    if(sec == 0) {
        buf[0] = 0;
        return;
    }
    char d[12];
    meter_duration_fmt(sec, d, sizeof(d));
    snprintf(buf, cap, "~%s", d);
}

void meter_countdown_fmt(uint32_t sec, char* buf, size_t cap) {
    unsigned long h = sec / 3600, m = (sec / 60) % 60, s = sec % 60;
    if(h)
        snprintf(buf, cap, "%lu:%02lu:%02lu", h, m, s);
    else
        snprintf(buf, cap, "%lu:%02lu", m, s);
}

uint32_t meter_due_slack(uint32_t interval_s) {
    uint32_t slack = interval_s / 10;
    return slack < 3 ? 3 : slack;
}

bool meter_overdue(uint32_t interval_s, uint32_t silent_s) {
    if(interval_s == 0) return false;
    return (uint64_t)silent_s > (uint64_t)interval_s * INTERVAL_OVERDUE_X;
}
