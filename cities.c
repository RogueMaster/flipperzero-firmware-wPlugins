#include "cities.h"

#include <stddef.h>

#define CITY(name, latitude, longitude, utc) \
    {name, latitude, longitude, utc}

static const SolarCompassCity europe[] = {
    CITY("Volgograd", 487, 445, 3),
    CITY("Moscow", 558, 376, 3),
    CITY("London", 515, -1, 0),
    CITY("Paris", 489, 24, 1),
    CITY("Berlin", 525, 134, 1),
    CITY("Madrid", 404, -37, 1),
    CITY("Rome", 419, 125, 1),
    CITY("Kyiv", 505, 305, 2),
    CITY("Istanbul", 410, 290, 3),
    CITY("Stockholm", 593, 181, 1),
};

static const SolarCompassCity asia[] = {
    CITY("Tokyo", 357, 1397, 9),
    CITY("Beijing", 399, 1164, 8),
    CITY("Shanghai", 312, 1215, 8),
    CITY("Dubai", 252, 553, 4),
    CITY("Bangkok", 138, 1005, 7),
    CITY("Singapore", 13, 1038, 8),
    CITY("Seoul", 376, 1270, 9),
    CITY("Hong Kong", 223, 1142, 8),
    CITY("Jakarta", -62, 1068, 7),
    CITY("Novosibirsk", 550, 829, 7),
};

static const SolarCompassCity africa[] = {
    CITY("Cairo", 300, 312, 2),
    CITY("Lagos", 65, 34, 1),
    CITY("Nairobi", -13, 368, 3),
    CITY("Johannesburg", -262, 280, 2),
    CITY("Cape Town", -339, 184, 2),
    CITY("Casablanca", 336, -76, 1),
    CITY("Accra", 56, -2, 0),
    CITY("Addis Ababa", 90, 387, 3),
    CITY("Tunis", 368, 102, 1),
    CITY("Algiers", 368, 31, 1),
};

static const SolarCompassCity north_america[] = {
    CITY("New York", 407, -740, -5),
    CITY("Toronto", 437, -794, -5),
    CITY("Chicago", 419, -876, -6),
    CITY("Mexico City", 194, -991, -6),
    CITY("Los Angeles", 341, -1182, -8),
    CITY("Vancouver", 493, -1231, -8),
    CITY("Denver", 397, -1050, -7),
    CITY("Houston", 298, -954, -6),
    CITY("Miami", 258, -802, -5),
    CITY("Anchorage", 612, -1499, -9),
};

static const SolarCompassCity south_america[] = {
    CITY("Sao Paulo", -236, -466, -3),
    CITY("Rio de Janeiro", -229, -432, -3),
    CITY("Buenos Aires", -346, -584, -3),
    CITY("Santiago", -334, -707, -4),
    CITY("Lima", -120, -770, -5),
    CITY("Bogota", 47, -741, -5),
    CITY("Quito", -2, -785, -5),
    CITY("Caracas", 105, -669, -4),
    CITY("Montevideo", -349, -562, -3),
    CITY("La Paz", -165, -682, -4),
};

static const SolarCompassCity oceania[] = {
    CITY("Sydney", -339, 1512, 10),
    CITY("Melbourne", -378, 1450, 10),
    CITY("Brisbane", -275, 1530, 10),
    CITY("Perth", -319, 1159, 8),
    CITY("Hobart", -429, 1473, 10),
    CITY("Canberra", -353, 1491, 10),
    CITY("Auckland", -368, 1748, 12),
    CITY("Wellington", -413, 1748, 12),
    CITY("Suva", -181, 1784, 12),
    CITY("Port Moresby", -94, 1472, 10),
};

static const SolarCompassCity* const continents[SOLAR_COMPASS_CONTINENT_COUNT] = {
    europe,
    asia,
    africa,
    north_america,
    south_america,
    oceania,
};

static const uint8_t city_counts[SOLAR_COMPASS_CONTINENT_COUNT] = {
    sizeof(europe) / sizeof(europe[0]),
    sizeof(asia) / sizeof(asia[0]),
    sizeof(africa) / sizeof(africa[0]),
    sizeof(north_america) / sizeof(north_america[0]),
    sizeof(south_america) / sizeof(south_america[0]),
    sizeof(oceania) / sizeof(oceania[0]),
};

uint8_t solar_compass_city_count(uint8_t continent) {
    return continent < SOLAR_COMPASS_CONTINENT_COUNT ? city_counts[continent] : 0;
}

const SolarCompassCity* solar_compass_city(uint8_t continent, uint8_t city) {
    if(continent >= SOLAR_COMPASS_CONTINENT_COUNT || city >= city_counts[continent]) {
        return NULL;
    }
    return &continents[continent][city];
}
