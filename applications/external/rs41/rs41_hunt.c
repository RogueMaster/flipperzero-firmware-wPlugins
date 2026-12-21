#include "rs41_hunt.h"
#include <string.h>

/* A 1 Hz sonde takes about 530 ms to send one frame. Allow for joining mid-frame. */
#define PROBE_MS       2200U
#define LOST_MS        8000U
#define PEAK_MARGIN_DB 8

void rs41_hunt_start(Rs41Hunt* h, int32_t selected_hz, uint32_t now) {
    h->selected_hz = selected_hz;
    h->frequency_hz = selected_hz;
    h->phase = Rs41HuntPriority;
    h->priority = 0;
    h->since = now;
    h->serial[0] = 0;
}

static void next_peak(Rs41Hunt* h, uint32_t now) {
    int peak = 0;
    for(int i = 1; i < RS41_HUNT_BINS; i++) {
        if(h->rssi[i] > h->rssi[peak]) peak = i;
    }
    if(h->rssi[peak] < h->threshold) {
        rs41_hunt_start(h, h->selected_hz, now);
        return;
    }

    /* The ~58 kHz filter can give a flat top across several 10 kHz bins.
     * Aim at its centre, then skip the same peak for the rest of this sweep. */
    int left = peak, right = peak;
    int top = h->rssi[peak] - 3;
    while(left > 0 && peak - left < 5 && h->rssi[left - 1] >= top)
        left--;
    while(right + 1 < RS41_HUNT_BINS && right - peak < 5 && h->rssi[right + 1] >= top)
        right++;
    int center = (left + right) / 2;
    for(int i = center - 5; i <= center + 5; i++) {
        if(i >= 0 && i < RS41_HUNT_BINS) h->rssi[i] = INT8_MIN;
    }
    h->frequency_hz = RS41_MIN_HZ + center * RS41_STEP_HZ;
    h->phase = Rs41HuntCandidate;
    h->since = now;
}

void rs41_hunt_sample(Rs41Hunt* h, int8_t rssi, uint32_t now) {
    int bin = (h->frequency_hz - RS41_MIN_HZ) / RS41_STEP_HZ;
    h->rssi[bin] = rssi;
    if(bin + 1 < RS41_HUNT_BINS) {
        h->frequency_hz += RS41_STEP_HZ;
        return;
    }

    int sum = 0;
    for(int i = 0; i < RS41_HUNT_BINS; i++)
        sum += h->rssi[i];
    h->threshold = sum / RS41_HUNT_BINS + PEAK_MARGIN_DB;
    next_peak(h, now);
}

bool rs41_hunt_expire(Rs41Hunt* h, uint32_t now) {
    static const int32_t priorities[] = {RS41_DEFAULT_HZ, 403700000};
    uint32_t limit = h->phase == Rs41HuntLocked ? LOST_MS : PROBE_MS;
    if(h->phase == Rs41HuntSweep || now - h->since < limit) return false;

    if(h->phase == Rs41HuntLocked) {
        rs41_hunt_start(h, h->selected_hz, now);
    } else if(h->phase == Rs41HuntCandidate) {
        next_peak(h, now);
    } else {
        while(h->priority < sizeof(priorities) / sizeof(priorities[0])) {
            int32_t hz = priorities[h->priority++];
            if(hz == h->selected_hz) continue;
            h->frequency_hz = hz;
            h->since = now;
            return true;
        }
        h->phase = Rs41HuntSweep;
        h->frequency_hz = RS41_MIN_HZ;
    }
    return true;
}

bool rs41_hunt_accept(Rs41Hunt* h, const char id[9], uint32_t now) {
    if(h->phase == Rs41HuntSweep) return false;
    for(unsigned i = 0; i < 8; i++) {
        char c = id[i];
        if(!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) return false;
    }
    if(h->phase == Rs41HuntLocked && memcmp(h->serial, id, 8) != 0) return false;
    memcpy(h->serial, id, 8);
    h->serial[8] = 0;
    h->phase = Rs41HuntLocked;
    h->since = now;
    return true;
}
