#include "subghz_wardriving_geo.h"

#include <stdio.h>

#define GEO_METERS_PER_DEGREE 111194.93f // 6371 km * pi / 180

// libm's cosf brings about 3K into the app, which stays in RAM. This is good to 3e-5 on
// the +-90 degrees of a latitude
static float subghz_geo_cos(float degrees) {
    const float x = degrees * (float)M_PI / 180.0f;
    const float x2 = x * x;
    return 1.0f +
           x2 * (-0.5f + x2 * (1.0f / 24.0f + x2 * (-1.0f / 720.0f + x2 * (1.0f / 40320.0f))));
}

bool subghz_geo_is_known(SubGhzGeoPoint point) {
    // Written so that NAN fails
    return (fabsf(point.latitude) <= 90.0f) && (fabsf(point.longitude) <= 180.0f) &&
           ((point.latitude != 0.0f) || (point.longitude != 0.0f));
}

SubGhzGeoWay subghz_geo_way(SubGhzGeoPoint from, SubGhzGeoPoint to) {
    float east = to.longitude - from.longitude;
    // The short way around, over the date line
    if(east > 180.0f) east -= 360.0f;
    if(east < -180.0f) east += 360.0f;

    // As on a flat map, which is right for the distances a signal is heard at
    const float x = east * subghz_geo_cos((from.latitude + to.latitude) / 2.0f);
    const float y = to.latitude - from.latitude;

    SubGhzGeoWay way = {
        .meters = sqrtf(x * x + y * y) * GEO_METERS_PER_DEGREE,
        .direction = SubGhzGeoDirectionNone,
    };
    if(!(way.meters >= 0.5f)) return way;

    // The border between two directions is at 22.5 degrees
    const float tan_border = 0.41421356f;
    const float ax = fabsf(x);
    const float ay = fabsf(y);
    if(ay < ax * tan_border) {
        way.direction = (x > 0) ? SubGhzGeoDirectionE : SubGhzGeoDirectionW;
    } else if(ax < ay * tan_border) {
        way.direction = (y > 0) ? SubGhzGeoDirectionN : SubGhzGeoDirectionS;
    } else if(y > 0) {
        way.direction = (x > 0) ? SubGhzGeoDirectionNE : SubGhzGeoDirectionNW;
    } else {
        way.direction = (x > 0) ? SubGhzGeoDirectionSE : SubGhzGeoDirectionSW;
    }
    return way;
}

const char* subghz_geo_format_distance(char* out, size_t size, float meters) {
    const uint32_t m = (uint32_t)(meters + 0.5f);
    if(m < 1000) {
        snprintf(out, size, "%lu", m);
        return "m";
    }
    const uint32_t tenths = (m + 50) / 100;
    if(tenths < 100) {
        snprintf(out, size, "%lu.%lu", tenths / 10, tenths % 10);
    } else {
        snprintf(out, size, "%lu", (m + 500) / 1000);
    }
    return "km";
}

const char* subghz_geo_direction_name(SubGhzGeoDirection direction) {
    static const char names[][3] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW", ""};
    return names[direction];
}
