#pragma once

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** A position in degrees. NAN: not known */
typedef struct {
    float latitude;
    float longitude;
} SubGhzGeoPoint;

#define SUBGHZ_GEO_NONE ((SubGhzGeoPoint){.latitude = NAN, .longitude = NAN})

/** Clockwise from north */
typedef enum {
    SubGhzGeoDirectionN,
    SubGhzGeoDirectionNE,
    SubGhzGeoDirectionE,
    SubGhzGeoDirectionSE,
    SubGhzGeoDirectionS,
    SubGhzGeoDirectionSW,
    SubGhzGeoDirectionW,
    SubGhzGeoDirectionNW,
    SubGhzGeoDirectionNone, // as good as the same place
} SubGhzGeoDirection;

typedef struct {
    float meters;
    SubGhzGeoDirection direction;
} SubGhzGeoWay;

/** Both numbers there, in range, and not 0/0, which is what a missing position turns into */
bool subghz_geo_is_known(SubGhzGeoPoint point);

/** How far and which way it is from one known position to another */
SubGhzGeoWay subghz_geo_way(SubGhzGeoPoint from, SubGhzGeoPoint to);

/** The number only: "35", "1.4", "120"
 *
 * @return its unit, "m" or "km"
 */
const char* subghz_geo_format_distance(char* out, size_t size, float meters);

/** "N", "NE", .. and an empty string for none */
const char* subghz_geo_direction_name(SubGhzGeoDirection direction);
