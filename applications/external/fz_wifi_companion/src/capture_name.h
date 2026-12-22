#pragma once
#include "protocol.h"

#define FW_EPOCH_MAX      4102444800u
#define FW_UTC_STAMP_SIZE 17

typedef enum {
    FwClockElapsed,
    FwClockSupplied,
    FwClockVilnius
} FwClockSource;

/* RTC calendar fields converted to Unix seconds as if UTC. Reject the missing
 * spring hour and the ambiguous autumn hour; no timezone is stored by the RTC.
 * Implements Europe/Vilnius EU rules for 2003..2099, not historical timezones. */
bool fw_vilnius_utc(uint32_t wall_time, uint32_t* utc);
bool fw_utc_stamp(uint32_t utc, char stamp[FW_UTC_STAMP_SIZE]);
bool fw_capture_filename(
    char name[FW_FILENAME_MAX + 1],
    const char* ssid,
    const char* bssid,
    uint32_t utc,
    unsigned suffix);
const char* fw_clock_source_name(FwClockSource source);
