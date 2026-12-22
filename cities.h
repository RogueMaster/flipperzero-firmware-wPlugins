#pragma once

#include <stdint.h>

#define SOLAR_COMPASS_CONTINENT_COUNT 6

typedef struct {
    const char* name;
    int16_t latitude_x10;
    int16_t longitude_x10;
    int8_t utc_offset;
} SolarCompassCity;

uint8_t solar_compass_city_count(uint8_t continent);
const SolarCompassCity* solar_compass_city(uint8_t continent, uint8_t city);
