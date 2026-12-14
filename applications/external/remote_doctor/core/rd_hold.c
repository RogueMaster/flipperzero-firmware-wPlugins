#include "rd_hold.h"

#include <stdio.h>
#include <string.h>

#include "rd_protocols.h"

#define PERCENT         100
#define US_PER_MS       1000
#define MS_PER_TENTH    100
#define TENTHS_PER_UNIT 10

static uint8_t garbled_percent(uint16_t garbled, uint16_t frames) {
    if(frames == 0) return 0;
    return (uint8_t)(((uint32_t)garbled * PERCENT + frames / 2) / frames);
}

static void
    measure_interval(const RdSignal* signal, const RdProtocolTiming* timing, RdHoldResult* result) {
    if(result->frames < 2) return;
    result->has_interval = true;
    result->interval_us = rd_meter_average_interval_us(&signal->meter);
    if(!timing || timing->repeat_period_us == 0) return;
    result->nominal_interval_us = timing->repeat_period_us;
    result->interval_percent = rd_percent_off(result->interval_us, timing->repeat_period_us);
}

void rd_hold_measure(const RdSignal* signal, RdHoldResult* result) {
    memset(result, 0, sizeof(*result));
    const RdMeter* meter = &signal->meter;
    if(signal->is_decoded) {
        memcpy(result->protocol, signal->protocol, sizeof(result->protocol));
        result->protocol[sizeof(result->protocol) - 1] = '\0';
    }
    result->frames = meter->frame_count;
    result->garbled_frames = rd_signal_garbled_frames(signal);
    result->decoded_frames = result->frames - result->garbled_frames;
    result->repeat_frames = result->decoded_frames > 0 ? result->decoded_frames - 1 : 0;
    result->garbled_percent = garbled_percent(result->garbled_frames, result->frames);
    result->span_ms = (rd_meter_span_us(meter) + US_PER_MS / 2) / US_PER_MS;

    /* Only a decoded protocol says which nominal timing applies. */
    const RdProtocolTiming* timing = signal->is_decoded ? rd_protocol_timing(signal->protocol) :
                                                          NULL;
    measure_interval(signal, timing, result);
    result->has_timing = rd_timing_deviation_percent(
        timing, meter->first_frame, meter->first_frame_count, &result->timing_percent);
}

void rd_hold_timing_words(int16_t percent, char* text, size_t size) {
    if(percent == 0) {
        snprintf(text, size, "on time");
    } else {
        snprintf(
            text, size, "%d%% %s", percent > 0 ? percent : -percent, percent > 0 ? "slow" : "fast");
    }
}

void rd_hold_format_seconds(uint32_t milliseconds, char* text, size_t size) {
    const uint32_t tenths = (milliseconds + MS_PER_TENTH / 2) / MS_PER_TENTH;
    snprintf(
        text,
        size,
        "%lu.%lu s",
        (unsigned long)(tenths / TENTHS_PER_UNIT),
        (unsigned long)(tenths % TENTHS_PER_UNIT));
}

uint8_t rd_hold_format_lines(
    const RdHoldResult* result,
    char lines[RD_HOLD_LINES_MAX][RD_HOLD_LINE_TEXT_MAX]) {
    uint8_t count = 0;
    if(result->frames == 0) {
        snprintf(lines[count++], RD_HOLD_LINE_TEXT_MAX, "No frames heard yet.");
        return count;
    }
    snprintf(
        lines[count++],
        RD_HOLD_LINE_TEXT_MAX,
        "Protocol: %.13s",
        result->protocol[0] ? result->protocol : "not decoded");
    snprintf(
        lines[count++],
        RD_HOLD_LINE_TEXT_MAX,
        "Frames: %u, %u repeats",
        (unsigned)result->frames,
        (unsigned)result->repeat_frames);
    snprintf(
        lines[count++],
        RD_HOLD_LINE_TEXT_MAX,
        "Garbled: %u (%u%%)",
        (unsigned)result->garbled_frames,
        (unsigned)result->garbled_percent);
    if(result->has_interval) {
        const unsigned long interval_ms =
            (unsigned long)((result->interval_us + US_PER_MS / 2) / US_PER_MS);
        if(result->nominal_interval_us) {
            snprintf(
                lines[count++],
                RD_HOLD_LINE_TEXT_MAX,
                "Repeat gap %lums %+d%%",
                interval_ms % 100000,
                result->interval_percent % 1000);
        } else {
            snprintf(
                lines[count++], RD_HOLD_LINE_TEXT_MAX, "Repeat gap %lu ms", interval_ms % 100000);
        }
    }
    char words[RD_HOLD_LINE_TEXT_MAX];
    if(result->has_timing) {
        rd_hold_timing_words(result->timing_percent, words, sizeof(words));
    } else {
        snprintf(words, sizeof(words), "no reference");
    }
    snprintf(lines[count++], RD_HOLD_LINE_TEXT_MAX, "Timing: %.14s", words);
    char seconds[RD_HOLD_LINE_TEXT_MAX];
    rd_hold_format_seconds(result->span_ms, seconds, sizeof(seconds));
    snprintf(lines[count++], RD_HOLD_LINE_TEXT_MAX, "Heard for %.12s", seconds);
    return count;
}
