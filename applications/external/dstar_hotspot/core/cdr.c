#include "cdr.h"

#include <string.h>

void cdr_init(Cdr* cdr, float bit_rate, CdrBitCallback cb, void* ctx) {
    memset(cdr, 0, sizeof(*cdr));
    cdr->cb = cb;
    cdr->ctx = ctx;
    cdr->nominal = 1e6f / bit_rate;
    cdr->period = cdr->nominal;
    cdr->next = cdr->period / 2;
    cdr->phase_gain = 0.25f;
    cdr->freq_gain = 0.002f;
    cdr->max_run_bits = 40;
}

void cdr_set_dc_comp(Cdr* cdr, bool on) {
    cdr->dc_comp = on;
    cdr->dc_locked = false;
    cdr->dc_bias = 0;
    cdr->dc_n = 0;
    memset(cdr->dc_hist, 0, sizeof(cdr->dc_hist));
}

// Duty-cycle compensation, measured on the bit-sync preamble only. There every run is one
// bit and every high+low pair two, so the bias is (high - low) / 2, exactly, within a few
// ms; random data can't give that (its high/low balance over a few dozen runs wanders by
// ~0.2 bit). From then on the bias is followed run by run (it fades as the CC1101's AFC
// pulls in), and dropped at the first glitch or long flat run, which is what noise and
// silence look like.
//
// Two limits, as fractions of a bit. The preamble measurement is capped at CDR_DC_PRE: on
// the recorded key-ups a fuller first correction lost a header that the cautious one,
// topped up by the tracking over the next few runs, decoded (and 0.4 is what was tested on
// air). The tracked value can never pass CDR_DC_LIMIT: beyond 0.75 the preamble's short
// half would itself be taken for a glitch.
#define CDR_DC_PRE   0.4f
#define CDR_DC_LIMIT 0.72f
static float dc_clamp(float b, float lim) {
    return b > lim ? lim : b < -lim ? -lim : b;
}

static float dc_correct(Cdr* cdr, bool level, float d) {
    const float T = cdr->nominal;
    if(d < T * 0.25f || d > T * (float)cdr->max_run_bits) {
        cdr_set_dc_comp(cdr, true);
        return d;
    }
    unsigned i = cdr->dc_n % CDR_DC_WINDOW;
    cdr->dc_hist[i] = level ? d : -d;
    cdr->dc_n++;
    if(cdr->dc_n >= CDR_DC_WINDOW) {
        bool preamble = true;
        float diff = 0;
        for(unsigned k = 0; k < CDR_DC_WINDOW && preamble; k++) {
            float v = cdr->dc_hist[(cdr->dc_n - 1 - k) % CDR_DC_WINDOW];
            float a = v < 0 ? -v : v;
            if(a > T * 1.75f) preamble = false; // more than one bit: not the preamble
            if(k & 1) {
                float u = cdr->dc_hist[(cdr->dc_n - k) % CDR_DC_WINDOW]; // the run after v
                float pair = a + (u < 0 ? -u : u);
                if(pair < T * 1.7f || pair > T * 2.3f) preamble = false;
                diff += v + u; // high adds, low subtracts
            }
        }
        if(preamble) {
            cdr->dc_bias =
                dc_clamp(diff / (float)CDR_DC_WINDOW, T * CDR_DC_PRE); // (high - low) / 2
            cdr->dc_locked = true;
        }
    }
    float c = level ? d - cdr->dc_bias : d + cdr->dc_bias;
    if(c < 1.0f) c = 1.0f;
    // Once locked, follow the bias as it fades (the CC1101's AFC pulls in over a few
    // hundred ms): how far this run lands from a whole number of bits.
    if(cdr->dc_locked) {
        float k = (float)(int)(c / T + 0.5f);
        if(k < 1) k = 1;
        float r = c - k * T;
        cdr->dc_bias = dc_clamp(cdr->dc_bias + 0.05f * (level ? r : -r), T * CDR_DC_LIMIT);
    }
    return c;
}

void cdr_run(Cdr* cdr, bool level, uint32_t duration_us) {
    const float T = cdr->period;
    float d = (float)duration_us;
    if(cdr->dc_comp) d = dc_correct(cdr, level, d);

    // Runs this short are glitches; their time still passes.
    if(d < T * 0.25f) {
        cdr->glitches++;
        cdr->next -= d;
        while(cdr->next < 0) {
            // A sample point fell inside the glitch: take its level.
            if(cdr->cb) cdr->cb(cdr->ctx, level ? 1 : 0);
            cdr->bits++;
            cdr->next += T;
        }
        return;
    }

    // Sample the run at each bit centre inside it.
    uint32_t n = 0;
    float t = cdr->next;
    while(t < d) {
        if(n < cdr->max_run_bits) {
            if(cdr->cb) cdr->cb(cdr->ctx, level ? 1 : 0);
            cdr->bits++;
        }
        n++;
        t += T;
    }
    cdr->next = t - d;

    // A long flat run means no signal: restart the clock at the next edge.
    if(n > cdr->max_run_bits) {
        cdr->period = cdr->nominal;
        cdr->next = cdr->period / 2;
        return;
    }

    // At a clean edge the next sample should be half a bit away.
    cdr->edges++;
    float err = cdr->next - T / 2;
    cdr->next -= cdr->phase_gain * err;
    cdr->period -= cdr->freq_gain * err;
    const float lo = cdr->nominal * 0.99f, hi = cdr->nominal * 1.01f;
    if(cdr->period < lo) cdr->period = lo;
    if(cdr->period > hi) cdr->period = hi;
}
