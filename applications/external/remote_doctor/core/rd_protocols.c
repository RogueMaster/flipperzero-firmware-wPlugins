#include "rd_protocols.h"

#include <string.h>

#define PERCENT                        100
/* A header this close to a firmware preamble is that protocol's, give or take
 * drift: the firmware itself accepts about 200 us on a 2.4 to 9 ms preamble. */
#define KNOWN_HEADER_TOLERANCE_PERCENT 10
/* Pulses this close to the unit count as one unit long, for protocols without a
 * header. Double-length cells sit 100 percent away and stay out. */
#define UNIT_WINDOW_PERCENT            35

/* Nominal values from the firmware's decoders and encoders
 * (flipperzero-firmware, lib/infrared/encoder_decoder, infrared_protocol_<name>_i.h; these
 * headers are not part of the SDK). Repeat periods are only given where the
 * firmware's encoder fixes one. */
static const RdProtocolTiming timings[] = {
    {"NEC", 9000, 4500, 560, 110000},
    {"NECext", 9000, 4500, 560, 110000},
    {"NEC42", 9000, 4500, 560, 110000},
    {"NEC42ext", 9000, 4500, 560, 110000},
    {"Samsung32", 4500, 4500, 550, 110000},
    {"SIRC", 2400, 600, 600, 45000},
    {"SIRC15", 2400, 600, 600, 45000},
    {"SIRC20", 2400, 600, 600, 45000},
    {"RC5", 0, 0, 888, 114000},
    {"RC5X", 0, 0, 888, 114000},
    {"RC6", 2666, 889, 444, 107000},
    {"RCA", 4000, 4000, 500, 0},
    {"Pioneer", 8500, 4225, 500, 0},
    {"Kaseikyo", 3456, 1728, 432, 0},
};

#define TIMING_COUNT (sizeof(timings) / sizeof(timings[0]))

const RdProtocolTiming* rd_protocol_timing(const char* name) {
    for(size_t i = 0; i < TIMING_COUNT; i++) {
        if(strcmp(timings[i].name, name) == 0) return &timings[i];
    }
    return NULL;
}

static uint32_t duration_of(int32_t pulse) {
    return pulse < 0 ? (uint32_t)(-(int64_t)pulse) : (uint32_t)pulse;
}

/* Rounded half away from zero, clamped to what an int16 holds. */
int16_t rd_percent_off(uint64_t measured, uint64_t nominal) {
    if(nominal == 0) return 0;
    const bool is_long = measured >= nominal;
    const uint64_t difference = is_long ? measured - nominal : nominal - measured;
    uint64_t percent = (difference * PERCENT + nominal / 2) / nominal;
    if(percent > INT16_MAX) percent = INT16_MAX;
    return is_long ? (int16_t)percent : (int16_t) - (int16_t)percent;
}

/* Mark plus space: an IR receiver stretches marks and shortens spaces by about
 * the same amount, so their sum shows the remote's clock, not the receiver's. */
static bool header_deviation(
    const RdProtocolTiming* timing,
    const int32_t* pulses,
    uint16_t pulse_count,
    int16_t* percent) {
    if(pulse_count < 2 || pulses[0] <= 0 || pulses[1] >= 0) return false;
    const uint64_t measured = (uint64_t)duration_of(pulses[0]) + duration_of(pulses[1]);
    *percent =
        rd_percent_off(measured, (uint64_t)timing->header_mark_us + timing->header_space_us);
    return true;
}

static bool is_near_unit(uint32_t duration, uint32_t unit) {
    const uint32_t window = unit * UNIT_WINDOW_PERCENT / PERCENT;
    return duration + window >= unit && duration <= unit + window;
}

/* Average one-unit mark plus average one-unit space, against two units. Both
 * averages are kept as fractions to avoid rounding twice. */
static bool unit_deviation(
    const RdProtocolTiming* timing,
    const int32_t* pulses,
    uint16_t pulse_count,
    int16_t* percent) {
    uint64_t mark_sum = 0, space_sum = 0;
    uint32_t mark_count = 0, space_count = 0;
    for(uint16_t i = 0; i < pulse_count; i++) {
        const uint32_t duration = duration_of(pulses[i]);
        if(!is_near_unit(duration, timing->unit_us)) continue;
        if(pulses[i] > 0) {
            mark_sum += duration;
            mark_count++;
        } else {
            space_sum += duration;
            space_count++;
        }
    }
    if(mark_count == 0 || space_count == 0) return false;
    const uint64_t measured = mark_sum * space_count + space_sum * mark_count;
    const uint64_t nominal = 2ULL * timing->unit_us * mark_count * space_count;
    *percent = rd_percent_off(measured, nominal);
    return true;
}

bool rd_timing_deviation_percent(
    const RdProtocolTiming* timing,
    const int32_t* pulses,
    uint16_t pulse_count,
    int16_t* percent) {
    if(!timing) return false;
    if(timing->header_mark_us) return header_deviation(timing, pulses, pulse_count, percent);
    return unit_deviation(timing, pulses, pulse_count, percent);
}

static bool is_close(uint32_t value, uint32_t nominal) {
    const uint32_t tolerance = nominal * KNOWN_HEADER_TOLERANCE_PERCENT / PERCENT;
    return value + tolerance >= nominal && value <= nominal + tolerance;
}

bool rd_header_is_known(uint16_t mark_us, uint16_t space_us) {
    if(mark_us == 0) return false;
    for(size_t i = 0; i < TIMING_COUNT; i++) {
        const RdProtocolTiming* timing = &timings[i];
        if(timing->header_mark_us == 0) continue;
        if(is_close(mark_us, timing->header_mark_us) &&
           is_close(space_us, timing->header_space_us))
            return true;
    }
    return false;
}
