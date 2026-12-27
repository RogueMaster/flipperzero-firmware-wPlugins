#include "astro.h"
#include "sgp4.h"
#include "tle.h"

#include <math.h>

#ifdef M_PI
#undef M_PI
#endif
#define M_PI ((double)3.14159265358979323846L)

static const double DEG2RAD = M_PI / ((double)180.0L);
static const double RAD2DEG = ((double)180.0L) / M_PI;
static const double EARTH_KM = ((double)6378.135L);

void astro_sun_radec(double unix_seconds, double* ra_rad, double* dec_rad, double* dist_au) {
    double jd = tle_julian_date(unix_seconds);
    double n = jd - ((double)2451545.0L);
    double L = fmod(((double)280.460L) + ((double)0.9856474L) * n, ((double)360.0L));
    double g = fmod(((double)357.528L) + ((double)0.9856003L) * n, ((double)360.0L)) * DEG2RAD;
    double lambda =
        (L + ((double)1.915L) * sin(g) + ((double)0.020L) * sin(((double)2.0L) * g)) * DEG2RAD;
    double eps = (((double)23.439L) - ((double)0.0000004L) * n) * DEG2RAD;
    *ra_rad = atan2(cos(eps) * sin(lambda), cos(lambda));
    *dec_rad = asin(sin(eps) * sin(lambda));
    *dist_au = ((double)1.00014L) - ((double)0.01671L) * cos(g) -
               ((double)0.00014L) * cos(((double)2.0L) * g);
}

static void observer_ecef(const Observer* observer, double ecef[3]) {
    double lat = observer->lat_deg * DEG2RAD;
    double lon = observer->lon_deg * DEG2RAD;
    double alt = observer->alt_m / ((double)1000.0L);
    double a = ((double)6378.137L);
    double f = ((double)1.0L) / ((double)298.257223563L);
    double e2 = f * (((double)2.0L) - f);
    double sinlat = sin(lat);
    double n = a / sqrt(((double)1.0L) - e2 * sinlat * sinlat);
    ecef[0] = (n + alt) * cos(lat) * cos(lon);
    ecef[1] = (n + alt) * cos(lat) * sin(lon);
    ecef[2] = (n * (((double)1.0L) - e2) + alt) * sinlat;
}

static void teme_to_ecef(const double teme[3], double unix_seconds, double ecef[3]) {
    double gmst = sgp4_gstime(tle_julian_date(unix_seconds));
    double c = cos(gmst);
    double s = sin(gmst);
    ecef[0] = c * teme[0] + s * teme[1];
    ecef[1] = -s * teme[0] + c * teme[1];
    ecef[2] = teme[2];
}

double astro_sun_elevation_deg(double unix_seconds, const Observer* observer) {
    double ra, dec, dist;
    astro_sun_radec(unix_seconds, &ra, &dec, &dist);
    double gmst = sgp4_gstime(tle_julian_date(unix_seconds));
    double lst = gmst + observer->lon_deg * DEG2RAD;
    double ha = lst - ra;
    double lat = observer->lat_deg * DEG2RAD;
    double sin_el = sin(lat) * sin(dec) + cos(lat) * cos(dec) * cos(ha);
    if(sin_el > ((double)1.0L)) sin_el = ((double)1.0L);
    if(sin_el < -((double)1.0L)) sin_el = -((double)1.0L);
    return asin(sin_el) * RAD2DEG;
}

bool astro_satellite_sunlit(const double sat_teme_km[3], double unix_seconds) {
    double ra, dec, dist_au;
    astro_sun_radec(unix_seconds, &ra, &dec, &dist_au);
    /* Sun vector in an equatorial frame close enough for shadow tests. */
    double sun[3] = {
        dist_au * ((double)149597870.7L) * cos(dec) * cos(ra),
        dist_au * ((double)149597870.7L) * cos(dec) * sin(ra),
        dist_au * ((double)149597870.7L) * sin(dec),
    };
    double sat_dot_sun =
        sat_teme_km[0] * sun[0] + sat_teme_km[1] * sun[1] + sat_teme_km[2] * sun[2];
    if(sat_dot_sun > ((double)0.0L)) return true;
    double sun_norm = sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
    double proj = sat_dot_sun / sun_norm;
    double sat_norm2 = sat_teme_km[0] * sat_teme_km[0] + sat_teme_km[1] * sat_teme_km[1] +
                       sat_teme_km[2] * sat_teme_km[2];
    double perp = sqrt(sat_norm2 - proj * proj);
    return perp > EARTH_KM;
}

void astro_look(
    const double sat_teme_km[3],
    double unix_seconds,
    const Observer* observer,
    LookAngle* look) {
    double sat[3];
    double obs[3];
    teme_to_ecef(sat_teme_km, unix_seconds, sat);
    observer_ecef(observer, obs);

    double rx = sat[0] - obs[0];
    double ry = sat[1] - obs[1];
    double rz = sat[2] - obs[2];
    double range = sqrt(rx * rx + ry * ry + rz * rz);

    double lat = observer->lat_deg * DEG2RAD;
    double lon = observer->lon_deg * DEG2RAD;
    double south = sin(lat) * cos(lon) * rx + sin(lat) * sin(lon) * ry - cos(lat) * rz;
    double east = -sin(lon) * rx + cos(lon) * ry;
    double zenith = cos(lat) * cos(lon) * rx + cos(lat) * sin(lon) * ry + sin(lat) * rz;

    double az = atan2(east, -south) * RAD2DEG;
    if(az < ((double)0.0L)) az += ((double)360.0L);
    double el = asin(zenith / range) * RAD2DEG;

    double sat_r = sqrt(sat[0] * sat[0] + sat[1] * sat[1] + sat[2] * sat[2]);
    look->azimuth_deg = az;
    look->elevation_deg = el;
    look->range_km = range;
    look->sat_lat_deg = asin(sat[2] / sat_r) * RAD2DEG;
    look->sat_lon_deg = atan2(sat[1], sat[0]) * RAD2DEG;
    look->sat_alt_km = sat_r - EARTH_KM;
}

double astro_moon_phase(double unix_seconds) {
    /* 0 new, 0.5 full. Synodic month from a known new moon. */
    double days =
        (unix_seconds - ((double)947182440.0L)) / ((double)86400.0L); /* 2000-01-06 18:14 UTC */
    double phase = fmod(days / ((double)29.530588853L), ((double)1.0L));
    if(phase < ((double)0.0L)) phase += ((double)1.0L);
    return phase;
}

const char* astro_moon_phase_name(double phase) {
    if(phase < ((double)0.03L) || phase > ((double)0.97L)) return "New";
    if(phase < ((double)0.22L)) return "Waxing crescent";
    if(phase < ((double)0.28L)) return "First quarter";
    if(phase < ((double)0.47L)) return "Waxing gibbous";
    if(phase < ((double)0.53L)) return "Full";
    if(phase < ((double)0.72L)) return "Waning gibbous";
    if(phase < ((double)0.78L)) return "Last quarter";
    return "Waning crescent";
}

const char* astro_compass(double azimuth_deg) {
    static const char* names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int idx = (int)floor((azimuth_deg + ((double)22.5L)) / ((double)45.0L)) % 8;
    if(idx < 0) idx += 8;
    return names[idx];
}
