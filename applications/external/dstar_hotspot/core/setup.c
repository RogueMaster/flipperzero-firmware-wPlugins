#include "setup.h"

#include <string.h>

static int32_t median(const int32_t* v, size_t n) {
    // n is small (a few seconds of 200 ms samples): insertion sort a copy.
    int32_t tmp[64];
    if(n > 64) n = 64;
    memcpy(tmp, v, n * sizeof(int32_t));
    for(size_t i = 1; i < n; i++) {
        int32_t x = tmp[i];
        size_t j = i;
        while(j > 0 && tmp[j - 1] > x) {
            tmp[j] = tmp[j - 1];
            j--;
        }
        tmp[j] = x;
    }
    return n % 2 ? tmp[n / 2] : (int32_t)(((int64_t)tmp[n / 2 - 1] + tmp[n / 2]) / 2);
}

int8_t
    setup_calibrate(int8_t current_steps, const int32_t* samples, size_t n, int32_t* residual_hz) {
    if(n == 0) {
        if(residual_hz) *residual_hz = 0;
        return current_steps;
    }
    int32_t m = median(samples, n);
    if(residual_hz) *residual_hz = m;
    // FREQEST = received carrier - our synthesizer. A radio heard below us
    // (negative) means we sit high: move the synthesizer down by as much.
    int32_t steps = m >= 0 ? (m + SETUP_SYNTH_STEP_HZ / 2) / SETUP_SYNTH_STEP_HZ :
                             -((-m + SETUP_SYNTH_STEP_HZ / 2) / SETUP_SYNTH_STEP_HZ);
    int32_t next = current_steps + steps;
    if(next > SETUP_OFFSET_MAX) next = SETUP_OFFSET_MAX;
    if(next < -SETUP_OFFSET_MAX) next = -SETUP_OFFSET_MAX;
    return (int8_t)next;
}

bool setup_tx_allowed(const SetupBand* bands, size_t n, uint32_t hz) {
    if(hz < SETUP_TX_MIN_HZ || hz > SETUP_TX_MAX_HZ) return false;
    if(n == 0) return true;
    for(size_t i = 0; i < n; i++)
        if(hz >= bands[i].start && hz <= bands[i].end) return true;
    return false;
}

static bool avoid(uint32_t hz) {
    // IARU R1 calling channels and the 433.92 MHz key-fob / sensor crowd (+-50 kHz).
    if(hz == 433450000UL || hz == 433500000UL) return true;
    if(hz > 433870000UL && hz < 433970000UL) return true;
    return false;
}

uint32_t setup_default_freq(const SetupBand* bands, size_t n) {
    if(setup_tx_allowed(bands, n, SETUP_FREQ_US_HOTSPOT)) return SETUP_FREQ_US_HOTSPOT;
    if(setup_tx_allowed(bands, n, SETUP_FREQ_434)) return SETUP_FREQ_434;
    for(uint32_t hz = SETUP_TX_MIN_HZ; hz <= SETUP_TX_MAX_HZ; hz += SETUP_CHANNEL_HZ)
        if(setup_tx_allowed(bands, n, hz) && !avoid(hz)) return hz;
    return 0;
}

bool setup_callsign(const char* in, char out[9]) {
    size_t k = 0;
    bool letter = false, digit = false;
    out[0] = 0;
    if(!in) return false;
    while(*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n')
        in++;
    // The callsign ends at whitespace (a file's newline) or a /suffix.
    for(; *in && *in != ' ' && *in != '/' && *in != '\t' && *in != '\r' && *in != '\n'; in++) {
        char c = *in;
        if(c >= 'a' && c <= 'z') c = (char)(c - 32);
        if(c >= 'A' && c <= 'Z') {
            letter = true;
        } else if(c >= '0' && c <= '9') {
            digit = true;
        } else {
            return false;
        }
        if(k == 8) return false;
        out[k++] = c;
    }
    out[k] = 0;
    return k >= 3 && letter && digit;
}

// Search order when the calibrated value itself doesn't decode: out to +-2.4 kHz in
// 0.8 kHz steps, then the points in between (a radio's window can be narrower than a step).
static const int8_t tune_search[] = {
    SETUP_TUNE_STEP,
    -SETUP_TUNE_STEP,
    2 * SETUP_TUNE_STEP,
    -2 * SETUP_TUNE_STEP,
    3 * SETUP_TUNE_STEP,
    -3 * SETUP_TUNE_STEP,
    SETUP_TUNE_STEP / 2,
    -SETUP_TUNE_STEP / 2,
    3 * SETUP_TUNE_STEP / 2,
    -3 * SETUP_TUNE_STEP / 2,
    5 * SETUP_TUNE_STEP / 2,
    -5 * SETUP_TUNE_STEP / 2};
#define TUNE_SEARCH_N (sizeof(tune_search) / sizeof(tune_search[0]))

enum {
    TuneAtZero, // testing the calibrated value
    TuneZeroUp, // 0 worked: does +1 probe step work too?
    TuneZeroDown, // 0 worked, + didn't: does - work?
    TuneSearch, // 0 didn't work: searching outward
    TuneExtend, // found one: does the next one further out work too?
    TuneDone,
};

void setup_tune_start(SetupTune* t) {
    memset(t, 0, sizeof(*t));
    t->stage = TuneAtZero;
    t->probe = 0;
    t->tries = 1;
}

static bool finish(SetupTune* t, int8_t result, bool failed) {
    t->result = result;
    t->failed = failed;
    t->stage = TuneDone;
    return true;
}

bool setup_tune_answer(SetupTune* t, bool shown) {
    int8_t sign;
    switch(t->stage) {
    case TuneAtZero:
        if(shown) {
            t->stage = TuneZeroUp;
            t->probe = SETUP_TUNE_STEP;
        } else {
            t->stage = TuneSearch;
            t->idx = 0;
            t->probe = tune_search[0];
        }
        break;
    case TuneZeroUp: // window covers 0; +step too means its middle is about half a step up
        if(shown) return finish(t, SETUP_TUNE_STEP / 2, false);
        t->stage = TuneZeroDown;
        t->probe = -SETUP_TUNE_STEP;
        break;
    case TuneZeroDown:
        return finish(t, shown ? -SETUP_TUNE_STEP / 2 : 0, false);
    case TuneSearch:
        if(shown) {
            t->first_ok = t->probe;
            sign = t->probe > 0 ? 1 : -1;
            t->stage = TuneExtend;
            // Coarse hit: look a full step further out. Fine hit (the window is narrow): half a step.
            t->probe =
                (int8_t)(t->probe + sign * (t->idx < 6 ? SETUP_TUNE_STEP : SETUP_TUNE_STEP / 2));
        } else if(++t->idx < TUNE_SEARCH_N) {
            t->probe = tune_search[t->idx];
        } else {
            return finish(t, 0, true);
        }
        break;
    case TuneExtend: // the window starts past first_ok's inner side; centre it
        sign = t->first_ok > 0 ? 1 : -1;
        if(!shown) return finish(t, t->first_ok, false);
        return finish(t, (int8_t)((t->first_ok + t->probe) / 2), false);
    default:
        return true;
    }
    t->tries++;
    return false;
}

bool setup_overload_step(SetupOverload* o, int rssi_dbm, bool decoding, uint32_t now) {
    now |= 1; // 0 means "never"
    if(rssi_dbm < SETUP_OVERLOAD_DBM || decoding) {
        o->since = 0;
        o->warned = false;
        return false;
    }
    if(!o->since) {
        o->since = now;
        return false;
    }
    if(now - o->since < SETUP_OVERLOAD_MS) return false;
    // Keyed again soon after the last overload: the user already knows.
    bool recent = o->last && o->since - o->last < SETUP_OVERLOAD_QUIET_MS;
    o->last = now;
    if(o->warned) return false;
    o->warned = true;
    return !recent;
}
