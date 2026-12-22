#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "i18n.h"

typedef enum {
    SolarCompassAccuracyMaximum,
    SolarCompassAccuracyMedium,
    SolarCompassAccuracyLow,
} SolarCompassAccuracy;

typedef enum {
    SolarCompassHemisphereNorthern,
    SolarCompassHemisphereSouthern,
} SolarCompassHemisphere;

typedef struct {
    bool configured;
    SolarCompassLanguage language;
    SolarCompassAccuracy accuracy;
    SolarCompassHemisphere hemisphere;
    int16_t latitude_x10;
    int16_t longitude_x10;
    int8_t utc_offset;
    uint8_t continent_index;
    uint8_t city_index;
} SolarCompassConfig;

void solar_compass_config_defaults(SolarCompassConfig* config);
bool solar_compass_config_load(SolarCompassConfig* config);
bool solar_compass_config_save(const SolarCompassConfig* config);
