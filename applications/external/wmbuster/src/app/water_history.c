#include "water_history.h"
#include "../protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

void water_history_init(WaterHistory* h, uint16_t today) {
    memset(h, 0, sizeof(*h));
    h->today = today;
}

static bool has(const WaterHistory* h, unsigned ago) {
    return (h->have >> ago) & 1u;
}

bool water_history_needs(const WaterHistory* h, uint16_t day) {
    /* A day after today is from a clock that was wrong then or is now. */
    return day <= h->today && h->today - day < WATER_HISTORY_READINGS && !has(h, h->today - day);
}

void water_history_put(WaterHistory* h, uint16_t day, uint32_t litres) {
    if(!water_history_needs(h, day)) return;
    const unsigned ago = h->today - day;
    /* Written before this one but dated later: the clock was ahead. */
    h->have &= ~0u << ago;
    h->litres[ago] = litres;
    h->have |= 1u << ago;
}

bool water_history_span(const WaterHistory* h, unsigned ago, WaterSpan* out) {
    if(ago < 1 || ago > WATER_HISTORY_DAYS) return false;
    unsigned from = ago, to = ago - 1;
    while(!has(h, from))
        if(++from > WATER_HISTORY_DAYS) return false;
    while(!has(h, to))
        if(to-- == 0) return false;
    const uint32_t a = h->litres[from], b = h->litres[to];
    *out = (WaterSpan){
        .first = (uint8_t)from,
        .last = (uint8_t)(to + 1),
        .fell = b < a,
        .litres = b < a ? 0 : b - a};
    return true;
}

unsigned water_history_step(const WaterHistory* h, unsigned ago, bool older) {
    WaterSpan s;
    if(water_history_span(h, ago, &s)) ago = older ? s.first : s.last;
    for(;;) {
        if(older ? ago >= WATER_HISTORY_DAYS : ago <= 1) return 0;
        ago = older ? ago + 1 : ago - 1;
        if(water_history_span(h, ago, &s)) return s.last;
    }
}

static uint32_t average(const WaterSpan* s) {
    const uint32_t days = s->first - s->last + 1u;
    return s->litres / days + (s->litres % days != 0);
}

unsigned water_history_height(const WaterHistory* h, const WaterSpan* s, unsigned max_h) {
    uint32_t top = 0;
    for(unsigned ago = 0; (ago = water_history_step(h, ago, true)) != 0;) {
        WaterSpan other;
        if(water_history_span(h, ago, &other) && average(&other) > top) top = average(&other);
    }
    uint32_t v = average(s);
    if(!v || !top) return 0;
    /* Room for the product in 32 bits: a 64-bit division takes 0.7 KB of code. */
    for(; top >> 24; v >>= 1)
        top >>= 1;
    const unsigned px = (unsigned)((v * max_h + top / 2) / top);
    return px ? px : 1;
}

static const char* const k_month[] =
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* Days since 1970 to day and month (0..11). */
static void civil(uint16_t days, unsigned* day, unsigned* month) {
    static const uint8_t len[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned d = days, year = 1970;
    /* 16 bits of days end in 2149; 2100 is not a leap year. */
    for(;; year++) {
        const unsigned n = (year % 4 == 0 && year != 2100) ? 366 : 365;
        if(d < n) break;
        d -= n;
    }
    unsigned m = 0;
    for(;; m++) {
        const unsigned n = len[m] + (m == 1 && year % 4 == 0 && year != 2100);
        if(d < n) break;
        d -= n;
    }
    *day = d + 1;
    *month = m;
}

void water_history_dates(const WaterHistory* h, const WaterSpan* s, char* out, size_t cap) {
    unsigned d1, m1, d2, m2;
    civil((uint16_t)(h->today - s->first), &d1, &m1);
    civil((uint16_t)(h->today - s->last), &d2, &m2);
    if(s->first == s->last)
        snprintf(out, cap, "%u %s", d1, k_month[m1]);
    else if(m1 == m2)
        snprintf(out, cap, "%u-%u %s", d1, d2, k_month[m1]);
    else
        snprintf(out, cap, "%u %s-%u %s", d1, k_month[m1], d2, k_month[m2]);
}

void water_history_amount(const WaterSpan* s, char* out, size_t cap) {
    if(s->fell)
        snprintf(out, cap, "reading fell");
    else if(s->litres < 10000)
        snprintf(out, cap, "%lu L", (unsigned long)s->litres);
    else
        snprintf(
            out,
            cap,
            "%lu.%lu m3",
            (unsigned long)(s->litres / 1000),
            (unsigned long)(s->litres % 1000 / 100));
}

bool water_history_is_water(uint16_t manuf, uint8_t version, uint8_t medium) {
    switch(medium) {
    case 0x06:
    case 0x07:
    case 0x15:
    case 0x16:
    case 0x17:
    case 0x62:
    case 0x72: /* Techem */
        return true;
    default:
        break;
    }
    /* Rows of the water drivers (src/drivers/europe/) with another type. */
    static const struct {
        char code[4];
        uint8_t version, medium;
    } k_other[] = {
        {"APT", 0x04, 0x11},
        {"APT", 0x03, 0x03},
        {"APT", 0x0F, 0x0F},
        {"GWF", 0x01, 0x0E},
        {"QDS", 0x33, 0x37},
        {"QDS", 0x35, 0x37},
        {"LSE", 0x33, 0x37},
        {"LSE", 0x35, 0x37},
        {"TCH", 0x52, 0x37},
        {"TCH", 0x95, 0x37},
    };
    char code[4];
    wmbus_manuf_decode(manuf, code);
    for(size_t i = 0; i < sizeof(k_other) / sizeof(k_other[0]); i++)
        if(k_other[i].version == version && k_other[i].medium == medium &&
           !memcmp(k_other[i].code, code, 3))
            return true;
    return false;
}
