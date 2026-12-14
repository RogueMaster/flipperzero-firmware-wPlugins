#pragma once

#include "rd_types.h"

/* Counts the frames of one signal as its pulses stream in and keeps the first
 * frame. Frames are bursts of light separated by RD_FRAME_GAP_MIN_US of
 * darkness. Times count from the first mark of the first frame. */
typedef struct {
    uint16_t frame_count; /* frames of at least RD_FRAME_MIN_PULSES pulses */
    uint32_t first_frame_start_us; /* on the meter's own clock */
    uint32_t last_frame_start_us;
    uint32_t last_frame_end_us;
    int32_t first_frame[RD_FRAME_PULSES_MAX]; /* microseconds; + light on, - light off */
    uint16_t first_frame_count;
    bool is_first_frame_cut; /* it had more pulses than fit */

    /* Running state. */
    uint32_t clock_us; /* start of the next pulse; wraps after 71 minutes, far past any test */
    bool is_in_frame;
    uint16_t frame_pulses;
    uint32_t frame_start_us;
} RdMeter;

void rd_meter_reset(RdMeter* meter);

/* level true is light on (a mark), as the infrared HAL reports it. */
void rd_meter_feed(RdMeter* meter, bool level, uint32_t duration_us);

/* The signal ended: closes the frame in progress. */
void rd_meter_finish(RdMeter* meter);

/* Average time from one frame start to the next; 0 with fewer than two frames. */
uint32_t rd_meter_average_interval_us(const RdMeter* meter);

/* First mark of the first frame to the end of the last frame; 0 without frames. */
uint32_t rd_meter_span_us(const RdMeter* meter);
