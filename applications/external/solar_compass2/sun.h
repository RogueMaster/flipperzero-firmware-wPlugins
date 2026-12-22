#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} SunDateTime;

typedef struct {
    double azimuth;
    double elevation;
} SunPosition;

double sun_normalize_angle(double angle);
double sun_north_angle_on_screen(double sun_azimuth, double screen_angle);
void sun_datetime_from_unix(int64_t timestamp, SunDateTime* date_time);
SunPosition sun_approximate_position(const SunDateTime* local_time, bool northern_hemisphere);
SunPosition sun_calculate(
    const SunDateTime* local_time,
    int utc_offset,
    double latitude,
    double longitude);
