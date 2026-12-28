/* Per-meter transmit interval, learned from the gaps between packets.
 *
 * Plain C with no furi dependencies so the host tests can build it.
 * MeterGaps is meant to live inside WmbusMeter: a zeroed struct is an
 * empty history, so meters_db's memset on insert/evict resets it. */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Gaps kept per meter; the estimate uses the newest ones only, so a meter
 * that changes its schedule is relearned within this many packets. */
#define METER_GAPS_LEN     8
/* A gap shorter than this is the same frame sent again (T1 meters can
 * repeat a telegram), not a new interval. */
#define INTERVAL_REPEAT_MS 2000
/* Gaps needed before an interval is shown. */
#define INTERVAL_MIN_GAPS  3
/* Silent for more than this many intervals: overdue. */
#define INTERVAL_OVERDUE_X 3

/* Gaps are kept in whole seconds (16 bits, up to about 18 h; longer gaps
 * are clamped), which is fine for intervals of 8 s and up and keeps the
 * 32-row table small. */
typedef struct {
    uint16_t gap_s[METER_GAPS_LEN];
    uint32_t last_ms; /* tick of the previous accepted packet */
    uint8_t head; /* index of the next write */
    uint8_t len; /* gaps stored, <= METER_GAPS_LEN */
    bool have_last;
} MeterGaps;

/* Record a packet heard at `now_ms` (a millisecond tick; wraparound is
 * fine). The first packet only starts the clock; a repeat inside
 * INTERVAL_REPEAT_MS is ignored. */
void meter_gaps_push(MeterGaps* g, uint32_t now_ms);

/* The meter's interval in seconds, 0 while unknown. The smallest steady
 * gap wins over the mean: a missed packet doubles a gap, so the estimate
 * is the median of the gaps close to the smallest gap that occurs at
 * least twice (within 15 %). */
uint32_t meter_interval_estimate(const MeterGaps* g);

/* "~8s", "~45s", "~4m", "~2h" (rounded). Empty for 0. */
void meter_interval_fmt(uint32_t sec, char* buf, size_t cap);

/* Short duration without "~": "8s", "4m", "2h", "3d". */
void meter_duration_fmt(uint32_t sec, char* buf, size_t cap);

/* Countdown "m:ss" (or "h:mm:ss" past an hour). */
void meter_countdown_fmt(uint32_t sec, char* buf, size_t cap);

/* Seconds past the expected time in which a packet is "due", not late. */
uint32_t meter_due_slack(uint32_t interval_s);

/* True when a meter with a known interval has been silent for more than
 * INTERVAL_OVERDUE_X intervals. */
bool meter_overdue(uint32_t interval_s, uint32_t silent_s);
