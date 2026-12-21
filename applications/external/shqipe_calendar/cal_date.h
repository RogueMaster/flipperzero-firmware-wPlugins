/*
 * Calendar: date arithmetic and the table of national days.
 *
 * Plain C with no firmware includes, so tests_host.c can check it on a laptop.
 * Dates are valid from 2000-01-01 to 2099-12-31 (the range of the RTC); every
 * function that returns a date keeps it inside that range.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAL_YEAR_MIN 2000
#define CAL_YEAR_MAX 2099
#define CAL_NAME_MAX 30 // longest national-day name, terminator not counted

#define CAL_AL 0x01 // Albania
#define CAL_KS 0x02 // Kosova

typedef struct {
    uint16_t year; // 2000-2099
    uint8_t month; // 1-12
    uint8_t day; // 1-31
} CalDate;

typedef struct {
    uint8_t month;
    uint8_t day;
    uint8_t countries; // CAL_AL, CAL_KS or both
    const char* name; // at most CAL_NAME_MAX characters, no country in it
} CalNationalDay;

/* ---- dates ---- */

bool cal_is_leap(uint16_t year);

/** Days in a month, 0 for a month outside 1-12. */
uint8_t cal_days_in_month(uint16_t year, uint8_t month);

bool cal_valid(CalDate date);

/** Nearest valid date to any three numbers (for a clock that was never set). */
CalDate cal_clamp(int32_t year, int32_t month, int32_t day);

/** Negative, zero or positive, like strcmp. */
int cal_compare(CalDate a, CalDate b);

/** Days since 2000-01-01 (which is day 0). */
int32_t cal_to_days(CalDate date);

/** Inverse of cal_to_days; a number outside the range gives the first or last date. */
CalDate cal_from_days(int32_t days);

/** 0 = Monday ... 6 = Sunday. */
uint8_t cal_weekday(CalDate date);

/** `to` minus `from`, in days. */
int32_t cal_days_between(CalDate from, CalDate to);

CalDate cal_add_days(CalDate date, int32_t days);

/** Same day in another month; the 31st becomes the last day of a shorter month. */
CalDate cal_add_months(CalDate date, int32_t months);

/** Grid column (0 = Monday) of the 1st of a month in a week that starts on Monday. */
uint8_t cal_first_column(uint16_t year, uint8_t month);

/** Week rows a month needs in that grid: 4, 5 or 6. */
uint8_t cal_week_rows(uint16_t year, uint8_t month);

/** "Jan" ... "Dec"; "" for a month outside 1-12. */
const char* cal_month_short(uint8_t month);

/** "Mon" ... "Sun" for 0-6; "" otherwise. */
const char* cal_weekday_short(uint8_t weekday);

/* ---- national days ---- */

size_t cal_national_count(void);

/** Table row, in date order from January; NULL past the end. */
const CalNationalDay* cal_national_at(size_t index);

/** The national day on this month and day, or NULL. */
const CalNationalDay* cal_national_find(uint8_t month, uint8_t day);

/** How many national days fall in the 12 months that start at `from` (inside the range). */
size_t cal_national_upcoming_count(CalDate from);

/** The index-th national day on or after `from`, in date order (0 = the nearest).
 *  `when` receives its date. NULL past the 12 months or past 2099. */
const CalNationalDay* cal_national_upcoming(CalDate from, size_t index, CalDate* when);

#ifdef __cplusplus
}
#endif
