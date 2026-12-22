#pragma once

#include <stdint.h>

typedef enum {
    SolarCompassLanguageEnglish,
    SolarCompassLanguageRussian,
} SolarCompassLanguage;

typedef struct {
    const char* start;
    const char* settings;
    const char* info;
    const char* ok_select;
    const char* language;
    const char* language_name;
    const char* latitude;
    const char* longitude;
    const char* settings_hint;
    const char* setup_required;
    const char* point_at_sun;
    const char* compass;
    const char* sun_below_horizon;
    const char* ok_adjust;
    const char* aiming_rotate;
    const char* aiming_brightness;
    const char* back;
    const char* accuracy;
    const char* continent;
    const char* city;
    const char* hemisphere;
    const char* approximate;
    const char* const* accuracy_names;
    const char* const* continent_names;
    const char* const* hemisphere_names;
    const char* const* info_lines;
    uint8_t info_line_count;
} SolarCompassStrings;

const SolarCompassStrings* solar_compass_strings(SolarCompassLanguage language);
