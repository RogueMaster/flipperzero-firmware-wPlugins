#include "rd_meter.h"

#include <string.h>

#define PULSE_DURATION_MAX ((uint32_t)INT32_MAX)

void rd_meter_reset(RdMeter* meter) {
    memset(meter, 0, sizeof(*meter));
}

/* Only pulses before the first counted frame closes belong to the first frame. */
static void keep_first_frame_pulse(RdMeter* meter, bool level, uint32_t duration_us) {
    if(meter->frame_count > 0) return;
    if(meter->first_frame_count >= RD_FRAME_PULSES_MAX) {
        meter->is_first_frame_cut = true;
        return;
    }
    const int32_t duration =
        (int32_t)(duration_us < PULSE_DURATION_MAX ? duration_us : PULSE_DURATION_MAX);
    meter->first_frame[meter->first_frame_count++] = level ? duration : -duration;
}

/* A glitch before the first real frame must not stay in front of it. */
static void start_frame(RdMeter* meter) {
    meter->is_in_frame = true;
    meter->frame_pulses = 0;
    meter->frame_start_us = meter->clock_us;
    if(meter->frame_count == 0) {
        meter->first_frame_count = 0;
        meter->is_first_frame_cut = false;
    }
}

static void count_pulse(RdMeter* meter) {
    if(meter->frame_pulses < UINT16_MAX) meter->frame_pulses++;
}

static void close_frame(RdMeter* meter) {
    if(!meter->is_in_frame) return;
    meter->is_in_frame = false;
    if(meter->frame_pulses < RD_FRAME_MIN_PULSES) return;
    if(meter->frame_count == 0) meter->first_frame_start_us = meter->frame_start_us;
    if(meter->frame_count < UINT16_MAX) meter->frame_count++;
    meter->last_frame_start_us = meter->frame_start_us;
    meter->last_frame_end_us = meter->clock_us;
}

void rd_meter_feed(RdMeter* meter, bool level, uint32_t duration_us) {
    if(level) {
        if(!meter->is_in_frame) start_frame(meter);
        count_pulse(meter);
        keep_first_frame_pulse(meter, level, duration_us);
    } else if(duration_us >= RD_FRAME_GAP_MIN_US) {
        close_frame(meter); /* the frame ended where this darkness began */
    } else if(meter->is_in_frame) {
        count_pulse(meter);
        keep_first_frame_pulse(meter, level, duration_us);
    }
    meter->clock_us += duration_us;
}

void rd_meter_finish(RdMeter* meter) {
    close_frame(meter);
}

uint32_t rd_meter_average_interval_us(const RdMeter* meter) {
    if(meter->frame_count < 2) return 0;
    const uint32_t total = meter->last_frame_start_us - meter->first_frame_start_us;
    return total / (uint32_t)(meter->frame_count - 1);
}

uint32_t rd_meter_span_us(const RdMeter* meter) {
    if(meter->frame_count == 0) return 0;
    return meter->last_frame_end_us - meter->first_frame_start_us;
}
