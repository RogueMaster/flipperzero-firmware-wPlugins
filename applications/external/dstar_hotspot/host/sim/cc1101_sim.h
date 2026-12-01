// What the Flipper's HAL would report from the CC1101 in asynchronous RX:
// a frequency-discriminator signal (Hz, any sample rate) is offset-corrected
// (the CC1101's AFC), sliced, sampled at 8x the data rate (the chip's own
// oversampling in async mode) and turned into (level, duration us) runs.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef void (*SimRunCallback)(void* ctx, bool level, uint32_t duration_us);

typedef struct {
    double fs, dt;
    double dc, dc_alpha;
    double lp, lp_alpha;
    double t; // time of the latest input sample, s
    double prev_y;
    bool have_prev;
    double next_sample, sample_dt;
    int level; // -1 = none yet
    double last_edge; // s
    uint64_t emitted_us; // sum of durations emitted
    bool invert;
    SimRunCallback cb;
    void* ctx;
} Cc1101Sim;

void cc1101_sim_init(Cc1101Sim* s, double fs, double dc_tau_s, double lp_hz, SimRunCallback cb, void* ctx);
void cc1101_sim_push(Cc1101Sim* s, float hz);
void cc1101_sim_flush(Cc1101Sim* s);
