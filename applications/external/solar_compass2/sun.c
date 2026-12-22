#include "sun.h"

#include <math.h>

#define SECONDS_PER_DAY 86400
#define SUN_PI 3.14159265358979323846L

static double radians(double degrees) {
    return degrees * SUN_PI / 180.0L;
}

static double degrees(double radians_value) {
    return radians_value * 180.0L / SUN_PI;
}

static double geom_mean_longitude(double t) {
    return fmod(280.46646L + t * (36000.76983L + 0.0003032L * t), 360.0L);
}

static double geom_mean_anomaly(double t) {
    return 357.52911L + t * (35999.05029L - 0.0001537L * t);
}

static double orbit_eccentricity(double t) {
    return 0.016708634L - t * (0.000042037L + 0.0000001267L * t);
}

static double obliquity_correction(double t) {
    double seconds = 21.448L - t * (46.8150L + t * (0.00059L - t * 0.001813L));
    double mean_obliquity = 23.0L + (26.0L + seconds / 60.0L) / 60.0L;
    double omega = 125.04L - 1934.136L * t;
    return mean_obliquity + 0.00256L * cos(radians(omega));
}

static double apparent_solar_longitude(double t) {
    double anomaly = radians(geom_mean_anomaly(t));
    double center = sin(anomaly) * (1.914602L - t * (0.004817L + 0.000014L * t)) +
                    sin(2.0L * anomaly) * (0.019993L - 0.000101L * t) +
                    sin(3.0L * anomaly) * 0.000289L;
    double true_longitude = geom_mean_longitude(t) + center;
    double omega = 125.04L - 1934.136L * t;
    return true_longitude - 0.00569L - 0.00478L * sin(radians(omega));
}

static double solar_declination(double t) {
    double obliquity = radians(obliquity_correction(t));
    double longitude = radians(apparent_solar_longitude(t));
    return asin(sin(obliquity) * sin(longitude));
}

static double equation_of_time(double t) {
    double obliquity = radians(obliquity_correction(t));
    double longitude = radians(geom_mean_longitude(t));
    double anomaly = radians(geom_mean_anomaly(t));
    double eccentricity = orbit_eccentricity(t);
    double y = tan(obliquity / 2.0L);
    y *= y;

    double result = y * sin(2.0L * longitude) - 2.0L * eccentricity * sin(anomaly) +
                    4.0L * eccentricity * y * sin(anomaly) * cos(2.0L * longitude) -
                    0.5L * y * y * sin(4.0L * longitude) -
                    1.25L * eccentricity * eccentricity * sin(2.0L * anomaly);
    return degrees(result) * 4.0L;
}

/* Convert local calendar time to Julian Day using the selected UTC offset. */
static double julian_day(const SunDateTime* local_time, int utc_offset) {
    int year = local_time->year;
    int month = local_time->month;
    if(month <= 2) {
        year--;
        month += 12;
    }

    int a = year / 100;
    int b = 2 - a + a / 4;
    double jd = floor(365.25L * (year + 4716)) + floor(30.6001L * (month + 1)) +
                local_time->day + b - 1524.5L;
    double local_minutes = local_time->hour * 60.0L + local_time->minute +
                           local_time->second / 60.0L;
    return jd + (local_minutes - utc_offset * 60.0L) / 1440.0L;
}

double sun_normalize_angle(double angle) {
    double result = fmod(angle, 360.0L);
    return result < 0.0L ? result + 360.0L : result;
}

/* The arrow points at the Sun, so north is the opposite angular offset. */
double sun_north_angle_on_screen(double sun_azimuth, double screen_angle) {
    return sun_normalize_angle(screen_angle - sun_azimuth);
}

void sun_datetime_from_unix(int64_t timestamp, SunDateTime* date_time) {
    int64_t days = timestamp / SECONDS_PER_DAY;
    int64_t seconds = timestamp % SECONDS_PER_DAY;
    if(seconds < 0) {
        seconds += SECONDS_PER_DAY;
        days--;
    }

    date_time->hour = seconds / 3600;
    date_time->minute = (seconds % 3600) / 60;
    date_time->second = seconds % 60;

    int64_t z = days + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned day_of_era = (unsigned)(z - era * 146097);
    unsigned year_of_era =
        (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    int year = (int)year_of_era + (int)era * 400;
    unsigned day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    unsigned month_prime = (5 * day_of_year + 2) / 153;
    unsigned day = day_of_year - (153 * month_prime + 2) / 5 + 1;
    int month = (int)month_prime + (month_prime < 10 ? 3 : -9);
    year += month <= 2;

    date_time->year = year;
    date_time->month = month;
    date_time->day = day;
}

/* Solar noon is south in the northern hemisphere and north in the southern one. */
SunPosition sun_approximate_position(const SunDateTime* local_time, bool northern_hemisphere) {
    double hour = local_time->hour + local_time->minute / 60.0L +
                  local_time->second / 3600.0L;
    double azimuth = northern_hemisphere ? 180.0L + 15.0L * (hour - 12.0L) :
                                           -15.0L * (hour - 12.0L);
    bool daylight = local_time->hour >= 6 && local_time->hour < 18;

    SunPosition position = {
        .azimuth = sun_normalize_angle(azimuth),
        .elevation = daylight ? 1.0L : -1.0L,
    };
    return position;
}

/* NOAA solar position: declination and equation of time determine the hour angle. */
SunPosition sun_calculate(
    const SunDateTime* local_time,
    int utc_offset,
    double latitude,
    double longitude) {
    double jd = julian_day(local_time, utc_offset);
    double t = (jd - 2451545.0L) / 36525.0L;
    double declination = solar_declination(t);
    double eq_time = equation_of_time(t);
    double local_minutes = local_time->hour * 60.0L + local_time->minute +
                           local_time->second / 60.0L;
    double true_solar_time =
        fmod(local_minutes + eq_time + 4.0L * longitude - 60.0L * utc_offset, 1440.0L);
    if(true_solar_time < 0.0L) {
        true_solar_time += 1440.0L;
    }
    double hour_angle = radians(true_solar_time / 4.0L - 180.0L);
    double latitude_rad = radians(latitude);

    double cos_zenith = sin(latitude_rad) * sin(declination) +
                        cos(latitude_rad) * cos(declination) * cos(hour_angle);
    if(cos_zenith > 1.0L) {
        cos_zenith = 1.0L;
    } else if(cos_zenith < -1.0L) {
        cos_zenith = -1.0L;
    }
    double zenith = acos(cos_zenith);

    double east = -cos(declination) * sin(hour_angle);
    double north = cos(latitude_rad) * sin(declination) -
                   sin(latitude_rad) * cos(declination) * cos(hour_angle);

    SunPosition position = {
        .azimuth = sun_normalize_angle(degrees(atan2(east, north))),
        .elevation = 90.0L - degrees(zenith),
    };
    return position;
}
