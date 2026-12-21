/*
 * Calendar: date arithmetic and the table of national days.
 * No firmware includes: see cal_date.h and tests_host.c.
 */
#include "cal_date.h"

#define CAL_DAYS_MAX 36524 // 2099-12-31 counted from 2000-01-01

/* ------------------------------------------------------------ national days */

/*
 * Fixed-date days only, in date order. The name carries no country: the
 * countries column does, and the screens add ", Albania" or ", Kosova" where
 * there is room, which gives the same wording as the Home banner
 * (banner_today in shqipe_home.c) for the three days both apps know.
 *
 * Sources: AL law = Albania's list of official holidays (law 7651 of 1992 and
 * its later amendments); KS law = Kosova's law 03/L-064 on official holidays.
 * Movable feasts (Easter, Bajram) are left out on purpose.
 */
static const CalNationalDay national_days[] = {
    {1, 1, CAL_AL | CAL_KS, "New Year's Day"}, // AL law, KS law (2 January is a day off too)
    {1, 7, CAL_KS, "Orthodox Christmas"}, // KS law
    {2, 17, CAL_KS, "Independence Day"}, // KS law; declared 17 February 2008
    {3, 7, CAL_AL | CAL_KS, "Teachers' Day"}, // custom, a working day; first Albanian school, 1887
    {3, 14, CAL_AL, "Dita e Veres (Summer Day)"}, // AL law since 2004
    {3, 22, CAL_AL, "Nevruz Day"}, // AL law; Bektashi feast
    {4, 9, CAL_KS, "Constitution Day"}, // KS law; constitution adopted 9 April 2008
    {5, 1, CAL_AL | CAL_KS, "Labour Day"}, // AL law, KS law
    {5, 5, CAL_AL, "Martyrs' Day"}, // custom, a working day; Dita e Deshmoreve
    {5, 9, CAL_KS, "Europe Day"}, // KS law
    {6, 12, CAL_KS, "Liberation Day"}, // 1999; a memorial day, "Peace Day" in the KS law
    {9, 5, CAL_AL, "Mother Teresa Day"}, // AL law; her feast day (she died on 5 September 1997)
    {11, 22, CAL_AL, "Alphabet Day"}, // AL law; Congress of Manastir, 1908
    {11, 28, CAL_AL, "Independence Day"}, // AL law; 1912, also Flag Day
    {11, 29, CAL_AL, "Liberation Day"}, // AL law; 1944
    {12, 8, CAL_AL, "National Youth Day"}, // AL law; student protests of 1990
    {12, 25, CAL_AL | CAL_KS, "Christmas Day"}, // AL law, KS law
};

#define NATIONAL_COUNT (sizeof(national_days) / sizeof(national_days[0]))

/* ------------------------------------------------------------ dates */

static const uint16_t days_before_month[12] =
    {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};

static const char* const month_names[12] =
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static const char* const weekday_names[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

bool cal_is_leap(uint16_t year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

uint8_t cal_days_in_month(uint16_t year, uint8_t month) {
    static const uint8_t lengths[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if(month < 1 || month > 12) return 0;
    if(month == 2 && cal_is_leap(year)) return 29;
    return lengths[month - 1];
}

bool cal_valid(CalDate date) {
    if(date.year < CAL_YEAR_MIN || date.year > CAL_YEAR_MAX) return false;
    if(date.month < 1 || date.month > 12) return false;
    return date.day >= 1 && date.day <= cal_days_in_month(date.year, date.month);
}

CalDate cal_clamp(int32_t year, int32_t month, int32_t day) {
    CalDate date;
    if(year < CAL_YEAR_MIN) year = CAL_YEAR_MIN;
    if(year > CAL_YEAR_MAX) year = CAL_YEAR_MAX;
    if(month < 1) month = 1;
    if(month > 12) month = 12;
    date.year = (uint16_t)year;
    date.month = (uint8_t)month;
    int32_t last = cal_days_in_month(date.year, date.month);
    if(day < 1) day = 1;
    if(day > last) day = last;
    date.day = (uint8_t)day;
    return date;
}

int cal_compare(CalDate a, CalDate b) {
    if(a.year != b.year) return a.year < b.year ? -1 : 1;
    if(a.month != b.month) return a.month < b.month ? -1 : 1;
    if(a.day != b.day) return a.day < b.day ? -1 : 1;
    return 0;
}

int32_t cal_to_days(CalDate date) {
    date = cal_clamp(date.year, date.month, date.day);
    int32_t years = date.year - CAL_YEAR_MIN;
    // every fourth year from 2000 to 2099 is a leap year, 2000 included
    int32_t days = years * 365 + (years + 3) / 4;
    days += days_before_month[date.month - 1];
    if(date.month > 2 && cal_is_leap(date.year)) days += 1;
    return days + date.day - 1;
}

CalDate cal_from_days(int32_t days) {
    if(days < 0) days = 0;
    if(days > CAL_DAYS_MAX) days = CAL_DAYS_MAX;
    CalDate date = {CAL_YEAR_MIN, 1, 1};
    while(true) {
        int32_t length = cal_is_leap(date.year) ? 366 : 365;
        if(days < length) break;
        days -= length;
        date.year++;
    }
    while(true) {
        int32_t length = cal_days_in_month(date.year, date.month);
        if(days < length) break;
        days -= length;
        date.month++;
    }
    date.day = (uint8_t)(days + 1);
    return date;
}

uint8_t cal_weekday(CalDate date) {
    // 2000-01-01 was a Saturday: column 5 when Monday is 0
    return (uint8_t)((cal_to_days(date) + 5) % 7);
}

int32_t cal_days_between(CalDate from, CalDate to) {
    return cal_to_days(to) - cal_to_days(from);
}

CalDate cal_add_days(CalDate date, int32_t days) {
    // keep the sum inside int32_t whatever the caller passes
    if(days > CAL_DAYS_MAX) days = CAL_DAYS_MAX;
    if(days < -CAL_DAYS_MAX) days = -CAL_DAYS_MAX;
    return cal_from_days(cal_to_days(date) + days);
}

CalDate cal_add_months(CalDate date, int32_t months) {
    const int32_t first = CAL_YEAR_MIN * 12;
    const int32_t last = CAL_YEAR_MAX * 12 + 11;
    date = cal_clamp(date.year, date.month, date.day);
    if(months > last) months = last;
    if(months < -last) months = -last;
    int32_t index = date.year * 12 + (date.month - 1) + months;
    if(index < first) index = first;
    if(index > last) index = last;
    return cal_clamp(index / 12, index % 12 + 1, date.day);
}

uint8_t cal_first_column(uint16_t year, uint8_t month) {
    return cal_weekday(cal_clamp(year, month, 1));
}

uint8_t cal_week_rows(uint16_t year, uint8_t month) {
    return (uint8_t)((cal_first_column(year, month) + cal_days_in_month(year, month) + 6) / 7);
}

const char* cal_month_short(uint8_t month) {
    return (month >= 1 && month <= 12) ? month_names[month - 1] : "";
}

const char* cal_weekday_short(uint8_t weekday) {
    return weekday < 7 ? weekday_names[weekday] : "";
}

/* ------------------------------------------------------------ national days: lookups */

size_t cal_national_count(void) {
    return NATIONAL_COUNT;
}

const CalNationalDay* cal_national_at(size_t index) {
    return index < NATIONAL_COUNT ? &national_days[index] : NULL;
}

const CalNationalDay* cal_national_find(uint8_t month, uint8_t day) {
    for(size_t i = 0; i < NATIONAL_COUNT; i++) {
        if(national_days[i].month == month && national_days[i].day == day) {
            return &national_days[i];
        }
    }
    return NULL;
}

// Rows of the (date-ordered) table that fall earlier in the year than `from`
static size_t national_before(CalDate from) {
    size_t n = 0;
    while(n < NATIONAL_COUNT &&
          (national_days[n].month < from.month ||
           (national_days[n].month == from.month && national_days[n].day < from.day))) {
        n++;
    }
    return n;
}

size_t cal_national_upcoming_count(CalDate from) {
    if(!cal_valid(from)) return 0;
    // the rows before `from` belong to next year, which does not exist after 2099
    if(from.year >= CAL_YEAR_MAX) return NATIONAL_COUNT - national_before(from);
    return NATIONAL_COUNT;
}

const CalNationalDay* cal_national_upcoming(CalDate from, size_t index, CalDate* when) {
    if(index >= cal_national_upcoming_count(from)) return NULL;
    size_t position = national_before(from) + index;
    const CalNationalDay* day = &national_days[position % NATIONAL_COUNT];
    if(when) {
        when->year = (uint16_t)(from.year + (position >= NATIONAL_COUNT ? 1 : 0));
        when->month = day->month;
        when->day = day->day;
    }
    return day;
}
