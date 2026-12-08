#include "signal.h"
#include <string.h>

static const float alphas[] = {0.6f, 0.35f, 0.18f};

void sig_reset(Sig* s) {
    memset(s, 0, sizeof(*s));
    s->peak = -127.0f;
}

void sig_push(Sig* s, int rssi, uint32_t now_ms, SigSmoothing sm) {
    float r = (float)rssi;
    if(!s->has) {
        s->value = r;
        s->has = true;
    } else {
        s->value += (r - s->value) * alphas[sm];
    }
    if(s->value > s->peak) s->peak = s->value;
    s->last_ms = now_ms;
    s->hist[s->hist_pos] = s->value;
    s->hist_pos = (uint8_t)((s->hist_pos + 1) % SIG_HIST);
    if(s->hist_len < SIG_HIST) s->hist_len++;
}

bool sig_lost(const Sig* s, uint32_t now_ms) {
    return !s->has || (uint32_t)(now_ms - s->last_ms) > SIG_LOST_MS;
}

void sig_reset_peak(Sig* s) {
    s->peak = s->has ? s->value : -127.0f;
}

SigBand sig_band(float rssi) {
    if(rssi >= -50) return SigBandHere;
    if(rssi >= -62) return SigBandClose;
    if(rssi >= -75) return SigBandNear;
    return SigBandFar;
}

const char* sig_band_name(SigBand b) {
    static const char* names[] = {"FAR", "NEAR", "CLOSE", "HERE"};
    return names[b];
}

/* Mean of `count` readings ending `skip` readings before the newest. */
static float mean_back(const Sig* s, int skip, int count) {
    float sum = 0;
    for(int i = 0; i < count; i++) {
        int k = (s->hist_pos - 1 - skip - i + 2 * SIG_HIST) % SIG_HIST;
        sum += s->hist[k];
    }
    return sum / (float)count;
}

SigTrend sig_trend(const Sig* s) {
    if(s->hist_len < 24) return SigTrendSteady;
    float diff = mean_back(s, 0, 8) - mean_back(s, 8, 16);
    if(diff > 1.5f) return SigTrendWarmer;
    if(diff < -1.5f) return SigTrendColder;
    return SigTrendSteady;
}

uint32_t sig_click_ms(float rssi) {
    float ms = (-rssi - 35.0f) * 26.0f;
    if(ms < 90.0f) return 90;
    if(ms > 1200.0f) return 1200;
    return (uint32_t)ms;
}
