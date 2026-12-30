#pragma once
/* Daily readings of a water meter and what they say about each day. No furi
 * includes, so it builds in the host tests.
 *
 * On the card there are telegrams, not readings: the first one of each day, as
 * received (water_history_file.h). They are turned into readings when the page
 * opens, as no driver is in memory before that. The consumption of a day is the
 * reading of the next day less its own. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Whole days on the page, up to yesterday. */
#define WATER_HISTORY_DAYS     30
#define WATER_HISTORY_READINGS (WATER_HISTORY_DAYS + 1)

/* Days since 1970 by the Flipper's clock, which has no time zone. */
#define WATER_HISTORY_DAY(ts)   ((uint16_t)((ts) / 86400u))
/* 2025-01-01. A day before it means that the clock was never set. */
#define WATER_HISTORY_FIRST_DAY 20089u

typedef struct {
    uint32_t litres[WATER_HISTORY_READINGS]; /* by days ago, [0] = today */
    uint32_t have; /* a bit for each reading there is */
    uint16_t today;
} WaterHistory;

void water_history_init(WaterHistory* h, uint16_t today);

/* Whether the page still needs a reading of `day`. */
bool water_history_needs(const WaterHistory* h, uint16_t day);
/* Only when it does. In the order they were written: readings of later days that
 * are there already came from a clock that was ahead, and go. */
void water_history_put(WaterHistory* h, uint16_t day, uint32_t litres);

/* A day, or several without a reading between them, of which only the sum is
 * known. */
typedef struct {
    uint8_t first, last; /* days ago; first >= last >= 1 */
    bool fell; /* the reading went down: `litres` is 0 and means nothing */
    uint32_t litres;
} WaterSpan;

/* What the day `ago` (1..WATER_HISTORY_DAYS) is part of; false when it lacks a
 * reading before or after it. */
bool water_history_span(const WaterHistory* h, unsigned ago, WaterSpan* out);

/* The next day with a span from `ago` on, older or newer; 0 when there is none.
 * Start from 0 with `older` for the newest one. */
unsigned water_history_step(const WaterHistory* h, unsigned ago, bool older);

/* Bar height in 1..max_h by the average of a day, 0 for no consumption; the
 * largest average has max_h, which is at most 128. */
unsigned water_history_height(const WaterHistory* h, const WaterSpan* s, unsigned max_h);

/* "28 Dec", "24-26 Dec" or "30 Nov-2 Dec". */
void water_history_dates(const WaterHistory* h, const WaterSpan* s, char* out, size_t cap);
/* "184 L", from 10 000 L on "12.3 m3", or "reading fell". */
void water_history_amount(const WaterSpan* s, char* out, size_t cap);

/* Whether the meter counts water: by the type it is shown with (`medium`,
 * meter_shown_medium), and for the few that send another type by their make. No
 * driver is asked, as none is in memory on Scan. */
bool water_history_is_water(uint16_t manuf, uint8_t version, uint8_t medium);
