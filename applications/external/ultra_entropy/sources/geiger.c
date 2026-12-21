/* S7 Geiger board: timestamps, glitch filter, detection. No firmware
 * dependencies. SPDX-License-Identifier: MIT */
#include "geiger.h"

#include <stddef.h>

static const char* const mode_names[GeigerModeCount] = {"Auto", "On", "Off"};

const char* geiger_mode_name(GeigerMode m) {
    return m < GeigerModeCount ? mode_names[m] : "?";
}

uint64_t geiger_extend(uint32_t overflows, uint16_t capture, bool overflow_pending) {
    uint64_t ovf = overflows;
    if(overflow_pending && capture < 0x8000u) ovf++;
    return (ovf << 16) | capture;
}

static void set_state(GeigerDetect* g, GeigerState s, uint32_t now_ms) {
    g->state = s;
    g->state_since_ms = now_ms;
}

static void start_listening(GeigerDetect* g, uint32_t now_ms) {
    set_state(g, GeigerSearching, now_ms);
    g->listen_since_ms = now_ms;
    g->have_last = false;
    g->pulses = 0;
}

void geiger_init(GeigerDetect* g, GeigerMode mode, uint32_t now_ms) {
    g->mode = mode < GeigerModeCount ? mode : GeigerAuto;
    g->have_last = false;
    g->last_ts = 0;
    g->last_pulse_ms = now_ms;
    g->pulses = 0;
    g->glitches = 0;
    g->listen_since_ms = now_ms;
    if(g->mode == GeigerOff) {
        set_state(g, GeigerIdle, now_ms);
    } else {
        start_listening(g, now_ms);
    }
}

void geiger_retry(GeigerDetect* g, uint32_t now_ms) {
    if(g->mode == GeigerOff) return;
    if(g->state == GeigerNoBoard || g->state == GeigerBusy) {
        start_listening(g, now_ms);
    } else if(g->state == GeigerLost) {
        /* Still listening: restart the search timer, keep the last pulse */
        set_state(g, GeigerSearching, now_ms);
    }
}

bool geiger_listening(const GeigerDetect* g) {
    return g->state == GeigerSearching || g->state == GeigerConnected || g->state == GeigerLost;
}

bool geiger_source_active(const GeigerDetect* g) {
    return g->state == GeigerConnected || g->state == GeigerLost;
}

void geiger_set_busy(GeigerDetect* g, uint32_t now_ms) {
    set_state(g, GeigerBusy, now_ms);
    g->have_last = false;
}

void geiger_forget_last(GeigerDetect* g) {
    g->have_last = false;
}

GeigerPulse geiger_pulse(GeigerDetect* g, uint64_t ts, uint32_t now_ms, uint64_t* interval) {
    if(g->have_last && ts - g->last_ts < GEIGER_GLITCH_TICKS) {
        g->glitches++;
        return GeigerPulseGlitch;
    }
    g->pulses++;
    g->last_pulse_ms = now_ms;
    if(g->state == GeigerSearching || g->state == GeigerLost) {
        set_state(g, GeigerConnected, now_ms);
    }
    const bool had = g->have_last;
    const uint64_t prev = g->last_ts;
    g->last_ts = ts;
    g->have_last = true;
    if(!had) return GeigerPulseFirst;
    *interval = ts - prev;
    return GeigerPulseInterval;
}

void geiger_poll(GeigerDetect* g, uint32_t now_ms) {
    switch(g->state) {
    case GeigerSearching:
        if(g->mode == GeigerAuto && now_ms - g->state_since_ms >= GEIGER_SEARCH_MS) {
            set_state(g, GeigerNoBoard, now_ms);
            g->have_last = false;
        }
        break;
    case GeigerConnected:
        if(now_ms - g->last_pulse_ms >= GEIGER_LOST_MS) set_state(g, GeigerLost, now_ms);
        break;
    default:
        break;
    }
}

uint32_t geiger_cpm(const GeigerDetect* g, uint32_t now_ms) {
    if(!geiger_listening(g)) return 0;
    const uint32_t dt = now_ms - g->listen_since_ms;
    if(dt < 10000u) return 0; /* too early to say */
    return (uint32_t)(g->pulses * 60000u / dt);
}
