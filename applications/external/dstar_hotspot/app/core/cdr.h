// Clock recovery for an asynchronous FSK data line.
//
// The Flipper's internal CC1101 can only run in asynchronous serial mode
// (its GDO2 drives the antenna switch, so there is no bit clock pin). The HAL
// reports the demodulated line as (level, duration in microseconds) runs.
// This turns those runs back into bits: it samples each run at the bit
// centres and nudges the sampling phase and rate on every clean edge.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*CdrBitCallback)(void* ctx, uint8_t bit);

typedef struct {
    CdrBitCallback cb;
    void* ctx;
    float period; // current bit period estimate, us
    float nominal;
    float next; // time from the latest edge to the next sample point, us
    float phase_gain;
    float freq_gain;
    uint32_t max_run_bits; // a run longer than this is noise/no signal: cut short
    // Duty-cycle (DC offset) compensation. A receiver tuned a little off the carrier
    // lengthens every high run and shortens every low one by the same amount; D-STAR's
    // alternating preamble shows it worst (seen 81% high on air). The bias is measured on
    // the preamble (the last CDR_DC_WINDOW runs, when they all look like single bits),
    // then followed run by run as it fades, and dropped at the first glitch or long run.
    bool dc_comp;
    bool dc_locked; // a preamble has been measured since the last reset
    float dc_bias; // us added to high runs (and removed from low runs) by the offset
    float dc_hist[16];
    uint32_t dc_n;
    // stats
    uint32_t edges;
    uint32_t bits;
    uint32_t glitches;
} Cdr;

#define CDR_DC_WINDOW 16 // runs of preamble (8 high/low pairs) to measure the bias on
void cdr_init(Cdr* cdr, float bit_rate, CdrBitCallback cb, void* ctx);
void cdr_set_dc_comp(Cdr* cdr, bool on);
// One run of the data line: `level` held for `duration_us`.
void cdr_run(Cdr* cdr, bool level, uint32_t duration_us);

#ifdef __cplusplus
}
#endif
