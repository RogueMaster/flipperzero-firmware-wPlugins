#include "cc1101_sim.h"

#include <math.h>
#include <string.h>

void cc1101_sim_init(Cc1101Sim* s, double fs, double dc_tau_s, double lp_hz, SimRunCallback cb, void* ctx) {
    memset(s, 0, sizeof(*s));
    s->fs = fs;
    s->dt = 1.0 / fs;
    s->dc_alpha = dc_tau_s > 0 ? 1.0 - exp(-s->dt / dc_tau_s) : 0;
    s->lp_alpha = lp_hz > 0 ? 1.0 - exp(-2 * M_PI * lp_hz * s->dt) : 1.0;
    s->sample_dt = 1.0 / (8 * 4800.0);
    s->next_sample = 0;
    s->level = -1;
    s->cb = cb;
    s->ctx = ctx;
}

static void edge(Cc1101Sim* s, double at, int new_level) {
    if(s->level >= 0) {
        // Durations rounded from absolute times, so they never drift.
        uint64_t end_us = (uint64_t)llround(at * 1e6);
        uint32_t d = (uint32_t)(end_us - s->emitted_us);
        s->emitted_us = end_us;
        bool lv = (s->level != 0) ^ s->invert;
        if(s->cb && d > 0) s->cb(s->ctx, lv, d);
    } else {
        s->emitted_us = (uint64_t)llround(at * 1e6);
    }
    s->level = new_level;
    s->last_edge = at;
}

void cc1101_sim_push(Cc1101Sim* s, float hz) {
    double x = hz;
    if(s->dc_alpha > 0) s->dc += s->dc_alpha * (x - s->dc);
    s->lp += s->lp_alpha * ((x - s->dc) - s->lp);
    double y = s->lp;
    double t = s->t;
    if(s->have_prev) {
        double t0 = t - s->dt;
        while(s->next_sample <= t) {
            double f = (s->next_sample - t0) / s->dt;
            double v = s->prev_y + f * (y - s->prev_y);
            int lv = v > 0;
            if(lv != s->level) edge(s, s->next_sample, lv);
            s->next_sample += s->sample_dt;
        }
    } else {
        s->next_sample = t;
    }
    s->prev_y = y;
    s->have_prev = true;
    s->t += s->dt;
}

void cc1101_sim_flush(Cc1101Sim* s) {
    if(s->level >= 0) edge(s, s->t, !s->level);
}
