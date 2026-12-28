#include "value_short.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define SHORT_LEN  8
#define MAX_DIGITS 24

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

void wmbus_value_short(const char* in, char* out, size_t cap) {
    if(cap == 0) return;
    const char* p = in;
    bool neg = *p == '-';
    if(neg) p++;

    /* All digits in one string, `point` of them before the decimal point:
     * a change of unit only moves the point. */
    char d[MAX_DIGITS + 1];
    size_t n = 0, point = 0;
    bool dot = false, ok = true;
    for(; is_digit(*p) || (*p == '.' && !dot); p++) {
        if(*p == '.') {
            dot = true;
            continue;
        }
        if(n >= MAX_DIGITS) {
            ok = false;
            break;
        }
        d[n++] = *p;
        if(!dot) point++;
    }
    if(!ok || point == 0 || *p != ' ' || !p[1]) {
        snprintf(out, cap, "%s", in);
        return;
    }
    const char* unit = p + 1;
    size_t zeros = 0; /* leading ones, of which one stays before the point */
    while(zeros + 1 < point && d[zeros] == '0')
        zeros++;
    memmove(d, d + zeros, n - zeros);
    n -= zeros;
    point -= zeros;

    char u[16];
    bool scaled = false;
    if(!strcmp(unit, "Wh") && point > 3) {
        unit = "kWh";
        point -= 3;
        scaled = true;
    }
    if(!strcmp(unit, "kWh") && point > 4) {
        unit = "MWh";
        point -= 3;
        scaled = true;
    }
    if(!strncmp(unit, "m^3", 3))
        snprintf(u, sizeof(u), "m3%s", unit + 3);
    else
        snprintf(u, sizeof(u), "%s", unit);

    size_t frac = n - point;
    /* The zeros a change of unit made say nothing. */
    if(scaled)
        while(frac && d[point + frac - 1] == '0')
            frac--;
    size_t fixed = (neg ? 1 : 0) + point + 1 + strlen(u);
    while(frac && fixed + 1 + frac > SHORT_LEN)
        frac--;

    if(frac)
        snprintf(
            out, cap, "%s%.*s.%.*s %s", neg ? "-" : "", (int)point, d, (int)frac, d + point, u);
    else
        snprintf(out, cap, "%s%.*s %s", neg ? "-" : "", (int)point, d, u);
}
