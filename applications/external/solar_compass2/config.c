#include "config.h"

#include <furi.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cities.h"

#define CONFIG_DIRECTORY   EXT_PATH("apps_data/solar_compass")
#define CONFIG_PATH        CONFIG_DIRECTORY "/config.txt"
#define CONFIG_BUFFER_SIZE 256

void solar_compass_config_defaults(SolarCompassConfig* config) {
    config->configured = false;
    config->language = SolarCompassLanguageEnglish;
    config->accuracy = SolarCompassAccuracyMaximum;
    config->hemisphere = SolarCompassHemisphereNorthern;
    config->latitude_x10 = 487;
    config->longitude_x10 = 445;
    config->utc_offset = 3;
    config->continent_index = 0;
    config->city_index = 0;
}

static bool read_value(const char* text, const char* key, long* value) {
    size_t key_length = strlen(key);
    const char* line = text;

    while(line && *line) {
        if(strncmp(line, key, key_length) == 0 && line[key_length] == '=') {
            char* end = NULL;
            *value = strtol(line + key_length + 1, &end, 10);
            return end != line + key_length + 1;
        }
        line = strchr(line, '\n');
        if(line) {
            line++;
        }
    }
    return false;
}

bool solar_compass_config_load(SolarCompassConfig* config) {
    solar_compass_config_defaults(config);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool opened = storage_file_open(file, CONFIG_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
    char buffer[CONFIG_BUFFER_SIZE] = {0};
    size_t bytes_read = 0;

    if(opened) {
        bytes_read = storage_file_read(file, buffer, sizeof(buffer) - 1);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    if(!opened || bytes_read == 0 || bytes_read == sizeof(buffer) - 1) {
        return false;
    }

    long configured;
    long language;
    long latitude;
    long longitude;
    long utc_offset;
    if(!read_value(buffer, "configured", &configured) ||
       !read_value(buffer, "language", &language) ||
       !read_value(buffer, "latitude_x10", &latitude) ||
       !read_value(buffer, "longitude_x10", &longitude) ||
       !read_value(buffer, "utc_offset", &utc_offset)) {
        return false;
    }

    long accuracy = SolarCompassAccuracyMaximum;
    long hemisphere = SolarCompassHemisphereNorthern;
    long continent = 0;
    long city = 0;
    read_value(buffer, "accuracy", &accuracy);
    read_value(buffer, "hemisphere", &hemisphere);
    read_value(buffer, "continent", &continent);
    read_value(buffer, "city", &city);

    if((configured != 0 && configured != 1) ||
       (language != SolarCompassLanguageEnglish && language != SolarCompassLanguageRussian) ||
       accuracy < SolarCompassAccuracyMaximum || accuracy > SolarCompassAccuracyLow ||
       hemisphere < SolarCompassHemisphereNorthern ||
       hemisphere > SolarCompassHemisphereSouthern || latitude < -900 || latitude > 900 ||
       longitude < -1800 || longitude > 1800 || utc_offset < -12 || utc_offset > 14 ||
       continent < 0 || continent >= SOLAR_COMPASS_CONTINENT_COUNT || city < 0 ||
       city >= solar_compass_city_count(continent)) {
        return false;
    }

    config->configured = configured == 1;
    config->language = language;
    config->accuracy = accuracy;
    config->hemisphere = hemisphere;
    config->latitude_x10 = latitude;
    config->longitude_x10 = longitude;
    config->utc_offset = utc_offset;
    config->continent_index = continent;
    config->city_index = city;
    return true;
}

bool solar_compass_config_save(const SolarCompassConfig* config) {
    char buffer[CONFIG_BUFFER_SIZE];
    int length = snprintf(
        buffer,
        sizeof(buffer),
        "configured=%d\nlanguage=%d\naccuracy=%d\nhemisphere=%d\n"
        "latitude_x10=%d\nlongitude_x10=%d\nutc_offset=%d\ncontinent=%d\ncity=%d\n",
        config->configured ? 1 : 0,
        config->language,
        config->accuracy,
        config->hemisphere,
        config->latitude_x10,
        config->longitude_x10,
        config->utc_offset,
        config->continent_index,
        config->city_index);
    if(length < 0 || (size_t)length >= sizeof(buffer)) {
        return false;
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, CONFIG_DIRECTORY);
    File* file = storage_file_alloc(storage);
    bool opened = storage_file_open(file, CONFIG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    size_t bytes_written = 0;

    if(opened) {
        bytes_written = storage_file_write(file, buffer, length);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    return opened && bytes_written == (size_t)length;
}
