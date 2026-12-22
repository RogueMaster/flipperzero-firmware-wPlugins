#include "capture_name.h"
#include <stdio.h>
#include <string.h>

static bool leap(unsigned year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}
static unsigned month_days(unsigned year, unsigned month) {
    static const unsigned days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[month - 1] + (month == 2 && leap(year));
}
static void date(uint32_t epoch, unsigned* year, unsigned* month, unsigned* day) {
    unsigned days = epoch / 86400u;
    *year = 1970;
    while(days >= 365u + leap(*year)) {
        days -= 365u + leap(*year);
        ++*year;
    }
    *month = 1;
    while(days >= month_days(*year, *month)) {
        days -= month_days(*year, *month);
        ++*month;
    }
    *day = days + 1;
}
bool fw_vilnius_utc(uint32_t wall_time, uint32_t* utc) {
    unsigned year, month, day;
    if(!utc || wall_time >= FW_EPOCH_MAX) return false;
    date(wall_time, &year, &month, &day);
    if(year < 2003) return false;
    bool summer = month > 3 && month < 10;
    if(month == 3 || month == 10) {
        /* Unix day zero was Thursday; Sunday is zero here. */
        unsigned last_weekday = (wall_time / 86400u + 4 + 31 - day) % 7;
        unsigned sunday = 31 - last_weekday;
        unsigned hour = wall_time % 86400u / 3600u;
        if(day == sunday && hour == 3) return false;
        if(month == 3)
            summer = day > sunday || (day == sunday && hour >= 4);
        else
            summer = day < sunday || (day == sunday && hour < 3);
    }
    *utc = wall_time - (summer ? 3u : 2u) * 3600u;
    return true;
}
bool fw_utc_stamp(uint32_t utc, char stamp[FW_UTC_STAMP_SIZE]) {
    if(!utc || utc > FW_EPOCH_MAX || !stamp) return false;
    unsigned year, month, day;
    date(utc, &year, &month, &day);
    return snprintf(
               stamp,
               FW_UTC_STAMP_SIZE,
               "%04u%02u%02uT%02u%02u%02uZ",
               year,
               month,
               day,
               (unsigned)(utc % 86400u / 3600u),
               (unsigned)(utc % 3600u / 60u),
               (unsigned)(utc % 60u)) == 16;
}
static bool safe(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_';
}
bool fw_capture_filename(
    char name[FW_FILENAME_MAX + 1],
    const char* ssid,
    const char* bssid,
    uint32_t utc,
    unsigned suffix) {
    if(!name || suffix > 999999 || utc > FW_EPOCH_MAX) return false;
    char ap[33] = {0};
    bool meaningful = false;
    if(ssid) {
        for(unsigned i = 0; i < 32 && ssid[i]; ++i) {
            unsigned char c = (unsigned char)ssid[i];
            ap[i] = safe(c) ? (char)c : '_';
            meaningful |= safe(c) && c != '_' && c != '-';
        }
    }
    if(!meaningful) {
        strcpy(ap, "ap_unknown");
        if(bssid && fw_mac(bssid)) {
            strcpy(ap, "ap_");
            unsigned n = 3;
            for(unsigned i = 0; i < 17; ++i) {
                char c = bssid[i];
                if(c != ':') ap[n++] = c >= 'a' && c <= 'f' ? (char)(c - 'a' + 'A') : c;
            }
            ap[n] = 0;
        }
    }
    char stamp[FW_UTC_STAMP_SIZE] = "utc-unset";
    if(utc && !fw_utc_stamp(utc, stamp)) return false;
    int n = suffix ? snprintf(name, FW_FILENAME_MAX + 1, "%s_%s_%06u.pcap", ap, stamp, suffix) :
                     snprintf(name, FW_FILENAME_MAX + 1, "%s_%s.pcap", ap, stamp);
    return n > 0 && n <= FW_FILENAME_MAX && fw_filename(name);
}
const char* fw_clock_source_name(FwClockSource source) {
    switch(source) {
    case FwClockVilnius:
        return "flipper_rtc_europe_vilnius";
    case FwClockSupplied:
        return "user_supplied";
    default:
        return "elapsed_only";
    }
}
