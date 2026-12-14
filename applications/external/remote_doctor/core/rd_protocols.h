#pragma once

#include "rd_types.h"

/* Nominal timings of a protocol the firmware decodes. */
typedef struct {
    const char* name; /* as infrared_get_protocol_name reports it */
    uint16_t header_mark_us; /* 0 when the protocol has no header (RC5) */
    uint16_t header_space_us;
    uint16_t unit_us; /* shortest mark or space; used when there is no header */
    uint32_t repeat_period_us; /* frame start to frame start while held; 0 unknown */
} RdProtocolTiming;

/* NULL for a protocol without a timing entry. */
const RdProtocolTiming* rd_protocol_timing(const char* name);

/* How far the frame's timing is from nominal, in percent: positive is slower
 * (longer pulses). Uses the header mark plus space when there is a header,
 * otherwise the average short mark plus short space. False when the frame has
 * nothing to measure. */
bool rd_timing_deviation_percent(
    const RdProtocolTiming* timing,
    const int32_t* pulses,
    uint16_t pulse_count,
    int16_t* percent);

/* True when a header is close to the preamble of a protocol the firmware
 * knows: such a frame should have decoded, so failing to is damage. */
bool rd_header_is_known(uint16_t mark_us, uint16_t space_us);

/* How far measured is from nominal, in percent, rounded: positive is longer. */
int16_t rd_percent_off(uint64_t measured, uint64_t nominal);
