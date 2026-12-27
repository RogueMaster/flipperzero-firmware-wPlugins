#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double lat_deg;
    double lon_deg;
    double alt_m;
} Observer;

typedef struct {
    double azimuth_deg;
    double elevation_deg;
    double range_km;
    double sat_lat_deg;
    double sat_lon_deg;
    double sat_alt_km;
} LookAngle;

void astro_sun_radec(double unix_seconds, double* ra_rad, double* dec_rad, double* dist_au);
double astro_sun_elevation_deg(double unix_seconds, const Observer* observer);
bool astro_satellite_sunlit(const double sat_teme_km[3], double unix_seconds);
void astro_look(
    const double sat_teme_km[3],
    double unix_seconds,
    const Observer* observer,
    LookAngle* look);
double astro_moon_phase(double unix_seconds);
const char* astro_moon_phase_name(double phase);
const char* astro_compass(double azimuth_deg);

#ifdef __cplusplus
}
#endif
