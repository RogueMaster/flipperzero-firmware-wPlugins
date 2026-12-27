// SPDX-License-Identifier: GPL-3.0-only
#include "mt_geo.h"

#include <stdio.h>

// In single precision, which the Cortex-M4's FPU does in hardware: doubles would be done
// in software, by 2 KB more code (in the app's RAM) and far more time. A float's 24 bits are
// plenty for what is shown, to the meter up to 10 km and to the hundred meters past it.
// Meters in 1e-7 of a degree of latitude.
#define MT_GEO_M_PER_UNIT 0.0111319f
#define MT_GEO_PI         3.14159265f
#define MT_GEO_TAN_22_5   0.41421356f

// |x| <= pi/2: the series is good to a few parts in 100000 there.
static float mt_geo_cos(float x) {
    float x2 = x * x;
    return 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720 + x2 * x2 * x2 * x2 / 40320;
}

uint32_t mt_geo_distance_m(
    int32_t lat1_i,
    int32_t lon1_i,
    int32_t lat2_i,
    int32_t lon2_i,
    const char** compass) {
    // Flat-earth, at the latitude between the two.
    int64_t dlon_i = (int64_t)lon2_i - lon1_i;
    if(dlon_i > 1800000000) dlon_i -= 3600000000LL; // the short way round the date line
    if(dlon_i < -1800000000) dlon_i += 3600000000LL;
    float mid = (float)(((int64_t)lat1_i + lat2_i) / 2) * 1e-7f * MT_GEO_PI / 180;
    float north = (float)((int64_t)lat2_i - lat1_i) * MT_GEO_M_PER_UNIT;
    float east = (float)dlon_i * MT_GEO_M_PER_UNIT * mt_geo_cos(mid);

    // Eight directions: which of |north| and |east| leads, by tan(22.5 degrees).
    float an = north < 0 ? -north : north;
    float ae = east < 0 ? -east : east;
    const char* c;
    if(an == 0 && ae == 0) {
        c = "";
    } else if(ae < an * MT_GEO_TAN_22_5) {
        c = north > 0 ? "N" : "S";
    } else if(an < ae * MT_GEO_TAN_22_5) {
        c = east > 0 ? "E" : "W";
    } else if(north > 0) {
        c = east > 0 ? "NE" : "NW";
    } else {
        c = east > 0 ? "SE" : "SW";
    }
    if(compass) *compass = c;
    return (uint32_t)(__builtin_sqrtf(north * north + east * east) + 0.5f);
}

void mt_geo_format(char* dst, size_t dst_size, uint32_t meters, const char* compass) {
    const char* sep = compass && compass[0] ? " " : "";
    if(!compass) compass = "";
    if(meters < 1000) {
        snprintf(dst, dst_size, "%lu m%s%s", (unsigned long)meters, sep, compass);
    } else if(meters < 100000) {
        unsigned long tenths = (meters + 50) / 100;
        snprintf(dst, dst_size, "%lu.%lu km%s%s", tenths / 10, tenths % 10, sep, compass);
    } else {
        snprintf(
            dst, dst_size, "%lu km%s%s", (unsigned long)((meters + 500) / 1000), sep, compass);
    }
}

// A decimal number at *p, in units of 10^-places, moved past. False when there is none.
static bool mt_geo_decimal(const char** p, uint8_t places, int64_t* value) {
    const char* s = *p;
    bool negative = false;
    if(*s == '-' || *s == '+') negative = *s++ == '-';
    int64_t whole = 0;
    uint8_t digits = 0;
    while(*s >= '0' && *s <= '9') {
        if(whole < 100000) whole = whole * 10 + (*s - '0');
        s++;
        digits++;
    }
    int64_t fraction = 0;
    uint8_t fraction_digits = 0;
    if(*s == '.') {
        s++;
        while(*s >= '0' && *s <= '9') {
            if(fraction_digits < places) {
                fraction = fraction * 10 + (*s - '0');
                fraction_digits++;
            }
            s++;
            digits++;
        }
    }
    if(!digits) return false;
    while(fraction_digits < places) {
        fraction *= 10;
        fraction_digits++;
    }
    int64_t scale = 1;
    for(uint8_t i = 0; i < places; i++)
        scale *= 10;
    *value = (whole * scale + fraction) * (negative ? -1 : 1);
    *p = s;
    return true;
}

bool mt_geo_parse_uri(
    const char* uri,
    int32_t* lat_i,
    int32_t* lon_i,
    int32_t* alt_m,
    bool* has_alt) {
    const char* p = uri;
    while(*p == ' ')
        p++;
    static const char scheme[] = "geo:";
    for(size_t i = 0; i < sizeof(scheme) - 1; i++) {
        char c = p[i];
        if(c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if(c != scheme[i]) return false;
    }
    p += sizeof(scheme) - 1;
    int64_t lat, lon, alt = 0;
    if(!mt_geo_decimal(&p, 7, &lat) || *p++ != ',' || !mt_geo_decimal(&p, 7, &lon)) return false;
    bool with_alt = false;
    if(*p == ',') {
        p++;
        with_alt = mt_geo_decimal(&p, 0, &alt);
        if(!with_alt) return false;
    }
    if(*p && *p != ';' && *p != '?' && *p != ' ') return false;
    if(lat < -900000000 || lat > 900000000 || lon < -1800000000 || lon > 1800000000) return false;
    if(lat == 0 && lon == 0) return false; // the "no fix" of every GPS: not a place
    if(alt < -1000 || alt > 100000) return false;
    *lat_i = (int32_t)lat;
    *lon_i = (int32_t)lon;
    *alt_m = (int32_t)alt;
    *has_alt = with_alt;
    return true;
}

static size_t mt_geo_put(char* dst, size_t dst_size, int32_t v, uint8_t places) {
    unsigned long a = v < 0 ? (unsigned long)(-(int64_t)v) : (unsigned long)v;
    unsigned long scale = 1;
    for(uint8_t i = 0; i < places; i++)
        scale *= 10;
    int n = snprintf(dst, dst_size, "%s%lu.%0*lu", v < 0 ? "-" : "", a / scale, places, a % scale);
    return n > 0 ? (size_t)n : 0;
}

size_t mt_geo_format_uri(
    char* dst,
    size_t dst_size,
    int32_t lat_i,
    int32_t lon_i,
    const int32_t* alt_m) {
    size_t n = (size_t)snprintf(dst, dst_size, "geo:");
    n += mt_geo_put(dst + n, n < dst_size ? dst_size - n : 0, lat_i, 7);
    n += (size_t)snprintf(dst + n, n < dst_size ? dst_size - n : 0, ",");
    n += mt_geo_put(dst + n, n < dst_size ? dst_size - n : 0, lon_i, 7);
    if(alt_m)
        n += (size_t)snprintf(dst + n, n < dst_size ? dst_size - n : 0, ",%ld", (long)*alt_m);
    return n < dst_size ? n : 0;
}

void mt_geo_format_position(char* dst, size_t dst_size, int32_t lat_i, int32_t lon_i) {
    // To five places, rounded.
    int32_t lat = (int32_t)((lat_i + (lat_i < 0 ? -50 : 50)) / 100);
    int32_t lon = (int32_t)((lon_i + (lon_i < 0 ? -50 : 50)) / 100);
    size_t n = mt_geo_put(dst, dst_size, lat, 5);
    n += (size_t)snprintf(dst + n, n < dst_size ? dst_size - n : 0, ", ");
    mt_geo_put(dst + n, n < dst_size ? dst_size - n : 0, lon, 5);
}

// Web Mercator with no libm (the firmware gives apps none): sin and ln by their series, in
// floats: within two pixels at zoom 16 (2^24 of them) to 70 degrees, where meshes are, and
// a few tens at the map's edge, where 1 + sin(lat) runs out of bits.

// |x| <= 1.49 (85 degrees): good to a few parts in 10^8.
static float mt_geo_sin(float x) {
    float x2 = x * x;
    float term = x;
    float sum = x;
    for(int n = 2; n <= 14; n += 2) {
        term *= -x2 / (float)(n * (n + 1));
        sum += term;
    }
    return sum;
}

// v > 0: v = m * 2^e with m near 1, then ln m = 2 atanh((m - 1) / (m + 1)).
static float mt_geo_ln(float v) {
    int e = 0;
    while(v > 1.41421356f) {
        v *= 0.5f;
        e++;
    }
    while(v < 0.70710678f) {
        v *= 2.0f;
        e--;
    }
    float t = (v - 1) / (v + 1);
    float t2 = t * t;
    float term = t;
    float sum = t;
    for(int n = 3; n <= 11; n += 2) {
        term *= t2;
        sum += term / (float)n;
    }
    return 2 * sum + (float)e * 0.69314718f;
}

void mt_geo_world_px(int32_t lat_i, int32_t lon_i, uint8_t zoom, int32_t* x, int32_t* y) {
    // In 32-bit pieces the Cortex-M4 does itself: 64-bit division and conversions are library
    // code, kilobytes of it in a plugin. The longitude as a fraction of the world, in 2^32
    // parts: (lon + 180) / 360 = v * 2^62 / 3.6e9 / 2^30.
    if(zoom > 22) zoom = 22;
    if(lon_i > 1800000000) lon_i = 1800000000;
    if(lon_i < -1800000000) lon_i = -1800000000;
    uint32_t v = (uint32_t)lon_i + 1800000000u;
    uint64_t frac = ((uint64_t)v * 1281023895u) >> 30;
    if(frac > 0xffffffffu) frac = 0xffffffffu;
    *x = (int32_t)((uint32_t)frac >> (24 - zoom));
    const int32_t limit = 850511287; // atan(sinh(pi)): the map's edge
    if(lat_i > limit) lat_i = limit;
    if(lat_i < -limit) lat_i = -limit;
    float s = mt_geo_sin((float)lat_i * 1e-7f * MT_GEO_PI / 180);
    // y = (1/2 - atanh(s) / (2 pi)) of the world, atanh(s) = ln((1 + s) / (1 - s)) / 2.
    float m = 0.5f - mt_geo_ln((1 + s) / (1 - s)) / (4 * MT_GEO_PI);
    if(m < 0) m = 0;
    uint32_t world = 256u << zoom;
    uint32_t py = (uint32_t)(m * (float)world);
    *y = (int32_t)(py >= world ? world - 1 : py);
}
