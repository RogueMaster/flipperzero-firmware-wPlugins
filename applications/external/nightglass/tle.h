#pragma once

#include "sgp4.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TLE_NAME_LEN 25
#define TLE_MAX_SATS 4
#define TLE_TEXT_MAX 1024

typedef struct {
    char name[TLE_NAME_LEN];
    char line1[70];
    char line2[70];
    int catalog;
    double epoch_unix;
    Sgp4Sat sat;
    bool ready;
} TleSat;

typedef struct {
    TleSat sats[TLE_MAX_SATS];
    int count;
} TleSet;

bool tle_checksum_ok(const char* line);
bool tle_parse_set(const char* text, TleSet* set, char* error, size_t error_len);
bool tle_extract_from_bytes(const uint8_t* data, size_t len, char* text, size_t text_len);

double tle_unix_from_civil(int year, int month, int day, int hour, int minute, int second);
void tle_civil_from_unix(
    double unix_seconds,
    int* year,
    int* month,
    int* day,
    int* hour,
    int* minute,
    int* second);
double tle_julian_date(double unix_seconds);

#ifdef __cplusplus
}
#endif
