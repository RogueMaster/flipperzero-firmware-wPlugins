#include "tle.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef M_PI
#undef M_PI
#endif
#define M_PI ((double)3.14159265358979323846L)

static const double DEG2RAD = M_PI / ((double)180.0L);

static bool is_leap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int days_before_month(int year, int month) {
    static const int days[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    int d = days[month - 1];
    if(month > 2 && is_leap(year)) d++;
    return d;
}

double tle_unix_from_civil(int year, int month, int day, int hour, int minute, int second) {
    int y = year;
    int era_days = 0;
    for(int yr = 1970; yr < y; yr++)
        era_days += is_leap(yr) ? 366 : 365;
    for(int yr = y; yr < 1970; yr++)
        era_days -= is_leap(yr) ? 366 : 365;
    int doy = days_before_month(year, month) + day - 1;
    return ((double)(era_days + doy) * ((double)86400.0L)) + hour * ((double)3600.0L) +
           minute * ((double)60.0L) + second;
}

void tle_civil_from_unix(
    double unix_seconds,
    int* year,
    int* month,
    int* day,
    int* hour,
    int* minute,
    int* second) {
    long long secs = (long long)floor(unix_seconds);
    long long days = secs / 86400;
    long long rem = secs % 86400;
    if(rem < 0) {
        rem += 86400;
        days -= 1;
    }
    *hour = (int)(rem / 3600);
    *minute = (int)((rem % 3600) / 60);
    *second = (int)(rem % 60);

    int y = 1970;
    while(true) {
        int diy = is_leap(y) ? 366 : 365;
        if(days >= diy) {
            days -= diy;
            y++;
        } else if(days < 0) {
            y--;
            days += is_leap(y) ? 366 : 365;
        } else {
            break;
        }
    }
    *year = y;
    int m = 1;
    while(m < 12) {
        int dim = days_before_month(y, m + 1) - days_before_month(y, m);
        if(days < dim) break;
        days -= dim;
        m++;
    }
    *month = m;
    *day = (int)days + 1;
}

double tle_julian_date(double unix_seconds) {
    return unix_seconds / ((double)86400.0L) + ((double)2440587.5L);
}

bool tle_checksum_ok(const char* line) {
    if(strlen(line) < 69) return false;
    int sum = 0;
    for(int i = 0; i < 68; i++) {
        char c = line[i];
        if(c >= '0' && c <= '9')
            sum += c - '0';
        else if(c == '-')
            sum += 1;
    }
    int expect = line[68] - '0';
    return (sum % 10) == expect;
}

static double parse_fixed(const char* line, int start, int len) {
    char buf[32];
    if(len >= (int)sizeof(buf)) len = (int)sizeof(buf) - 1;
    memcpy(buf, line + start, (size_t)len);
    buf[len] = 0;
    return strtod(buf, NULL);
}

static double parse_exp(const char* line, int start) {
    /* Columns like " 84233-4" meaning 0.84233e-4, or " 00000+0". */
    char field[9];
    memcpy(field, line + start, 8);
    field[8] = 0;
    char sign = field[6];
    int exp = field[7] - '0';
    char mant[7];
    memcpy(mant, field, 6);
    mant[6] = 0;
    double value = strtod(mant, NULL) * ((double)1.0e-5L);
    if(field[0] == '-') value = -value;
    if(sign == '-') exp = -exp;
    return value * pow(((double)10.0L), exp);
}

static void trim_copy(char* dst, size_t dst_len, const char* src) {
    while(*src == ' ')
        src++;
    size_t n = strlen(src);
    while(n > 0 && (src[n - 1] == ' ' || src[n - 1] == '\r'))
        n--;
    if(n >= dst_len) n = dst_len - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

static bool parse_pair(
    const char* name,
    const char* line1,
    const char* line2,
    TleSat* out,
    char* error,
    size_t error_len) {
    if(strlen(line1) < 69 || strlen(line2) < 69 || line1[0] != '1' || line2[0] != '2') {
        snprintf(error, error_len, "TLE lines are incomplete");
        return false;
    }
    if(!tle_checksum_ok(line1) || !tle_checksum_ok(line2)) {
        snprintf(error, error_len, "TLE checksum failed");
        return false;
    }

    memset(out, 0, sizeof(*out));
    trim_copy(out->name, sizeof(out->name), name && name[0] ? name : "SAT");
    memcpy(out->line1, line1, 69);
    out->line1[69] = 0;
    memcpy(out->line2, line2, 69);
    out->line2[69] = 0;
    out->catalog = (int)parse_fixed(line1, 2, 5);

    int year2 = (int)parse_fixed(line1, 18, 2);
    int year = year2 < 57 ? 2000 + year2 : 1900 + year2;
    double day = parse_fixed(line1, 20, 12);
    int whole = (int)floor(day);
    double frac = day - whole;
    /* Day 1 is January 1. */
    double epoch_unix = tle_unix_from_civil(year, 1, 1, 0, 0, 0) +
                        (whole - 1) * ((double)86400.0L) + frac * ((double)86400.0L);
    out->epoch_unix = epoch_unix;

    double bstar = parse_exp(line1, 53);
    double incl = parse_fixed(line2, 8, 8) * DEG2RAD;
    double node = parse_fixed(line2, 17, 8) * DEG2RAD;
    double ecc = parse_fixed(line2, 26, 7) * ((double)1.0e-7L);
    double argp = parse_fixed(line2, 34, 8) * DEG2RAD;
    double mo = parse_fixed(line2, 43, 8) * DEG2RAD;
    double rev_per_day = parse_fixed(line2, 52, 11);
    double no_kozai = rev_per_day * ((double)2.0L) * M_PI / ((double)1440.0L);

    if(!sgp4_init(&out->sat, epoch_unix, bstar, ecc, argp, incl, mo, no_kozai, node)) {
        snprintf(error, error_len, "Orbit is not a near-Earth TLE");
        return false;
    }
    out->ready = true;
    return true;
}

static const char* next_line(const char* text, char* line, size_t line_len) {
    if(!text || !*text) return NULL;
    size_t n = 0;
    while(text[n] && text[n] != '\n')
        n++;
    size_t copy = n;
    if(copy > 0 && text[copy - 1] == '\r') copy--;
    if(copy >= line_len) copy = line_len - 1;
    memcpy(line, text, copy);
    line[copy] = 0;
    return text[n] ? text + n + 1 : text + n;
}

bool tle_parse_set(const char* text, TleSet* set, char* error, size_t error_len) {
    memset(set, 0, sizeof(*set));
    char line[96];
    char pending_name[TLE_NAME_LEN] = "";
    char line1[96] = "";
    const char* cursor = text;
    error[0] = 0;

    while((cursor = next_line(cursor, line, sizeof(line))) != NULL) {
        if(line[0] == 0) continue;
        if(line[0] == '1' && line[1] == ' ') {
            snprintf(line1, sizeof(line1), "%s", line);
            continue;
        }
        if(line[0] == '2' && line[1] == ' ') {
            if(line1[0] == 0) {
                snprintf(error, error_len, "TLE line 2 has no line 1");
                return false;
            }
            if(set->count >= TLE_MAX_SATS) break;
            if(!parse_pair(pending_name, line1, line, &set->sats[set->count], error, error_len)) {
                return false;
            }
            set->count++;
            line1[0] = 0;
            pending_name[0] = 0;
            continue;
        }
        trim_copy(pending_name, sizeof(pending_name), line);
    }

    if(set->count == 0) {
        snprintf(error, error_len, "No TLE pairs found");
        return false;
    }
    return true;
}

bool tle_extract_from_bytes(const uint8_t* data, size_t len, char* text, size_t text_len) {
    size_t out = 0;
    for(size_t i = 0; i < len && out + 1 < text_len; i++) {
        uint8_t c = data[i];
        if(c == '\n' || c == '\r' || (c >= 32 && c < 127)) {
            text[out++] = (char)c;
        } else if(out > 0 && text[out - 1] != '\n') {
            text[out++] = '\n';
        }
    }
    text[out] = 0;
    return strstr(text, "1 ") != NULL && strstr(text, "2 ") != NULL;
}
