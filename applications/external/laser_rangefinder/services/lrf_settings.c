#include "lrf_settings.h"
#include "../measurement/tilt_math.h"
#include <flipper_format/flipper_format.h>
#include <storage/storage.h>
#include <math.h>
#include <string.h>

#define SETTINGS_PATH      APP_DATA_PATH("settings.cfg")
#define SETTINGS_TEMP_PATH APP_DATA_PATH("settings.tmp")
#define SETTINGS_HEADER    "Flipper LRF Settings"
#define SETTINGS_VERSION   4U

static const uint32_t intervals[] = {500, 1000, 2000, 5000};
static const char* interval_labels[] = {"0.5 s", "1 s", "2 s", "5 s"};

void lrf_settings_defaults(LrfSettings* s) {
    *s = (LrfSettings){
        .scan_interval = 1, .sound = true, .vibration = true, .reference = {0, 0, 1}};
}

uint32_t lrf_settings_scan_interval_ms(const LrfSettings* s) {
    return intervals[s->scan_interval < COUNT_OF(intervals) ? s->scan_interval : 1];
}

const char* lrf_settings_label(LrfSetting setting) {
    static const char* labels[] = {"Mode", "Units", "Interval", "Sound", "Vibration"};
    return setting < LrfSettingCount ? labels[setting] : "";
}

const char* lrf_settings_value_label(const LrfSettings* s, LrfSetting setting) {
    static const char* speeds[] = {"Auto", "Slow", "Fast"};
    static const char* units[] = {"m", "ft", "in"};
    switch(setting) {
    case LrfSettingSpeed:
        return speeds[s->speed < LrfSpeedCount ? s->speed : 0];
    case LrfSettingUnit:
        return units[s->unit < LrfUnitCount ? s->unit : 0];
    case LrfSettingScanInterval:
        return interval_labels[s->scan_interval < COUNT_OF(intervals) ? s->scan_interval : 1];
    case LrfSettingSound:
        return s->sound ? "On" : "Off";
    case LrfSettingVibration:
        return s->vibration ? "On" : "Off";
    default:
        return "";
    }
}

void lrf_settings_step(LrfSettings* s, LrfSetting setting, int direction) {
    unsigned value, count;
    switch(setting) {
    case LrfSettingSpeed:
        value = s->speed;
        count = LrfSpeedCount;
        break;
    case LrfSettingUnit:
        value = s->unit;
        count = LrfUnitCount;
        break;
    case LrfSettingScanInterval:
        value = s->scan_interval;
        count = COUNT_OF(intervals);
        break;
    case LrfSettingSound:
        s->sound = !s->sound;
        return;
    case LrfSettingVibration:
        s->vibration = !s->vibration;
        return;
    default:
        return;
    }
    value = (value + (direction < 0 ? count - 1 : 1)) % count;
    if(setting == LrfSettingSpeed)
        s->speed = (LrfSpeed)value;
    else if(setting == LrfSettingUnit)
        s->unit = (LrfUnit)value;
    else
        s->scan_interval = value;
}

static bool read_value(FlipperFormat* ff, const char* key, uint32_t* out, uint32_t limit) {
    flipper_format_rewind(ff);
    return flipper_format_read_uint32(ff, key, out, 1) && *out < limit;
}

void lrf_settings_load(LrfSettings* s) {
    lrf_settings_defaults(s);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    uint32_t version = 0;
    if(flipper_format_file_open_existing(ff, SETTINGS_PATH)) {
        if(flipper_format_read_header(ff, header, &version) &&
           furi_string_cmp_str(header, SETTINGS_HEADER) == 0 && version >= 1 &&
           version <= SETTINGS_VERSION) {
            uint32_t value;
            if(read_value(ff, "Speed", &value, LrfSpeedCount)) s->speed = value;
            if(read_value(ff, "Units", &value, LrfUnitCount)) s->unit = value;
            if(version >= 4) {
                if(read_value(ff, "ScanInterval", &value, COUNT_OF(intervals)))
                    s->scan_interval = value;
                if(read_value(ff, "Sound", &value, 2)) s->sound = value;
                if(read_value(ff, "Vibration", &value, 2)) s->vibration = value;
            }
            if(version >= 3) {
                float reference[3], edges[4];
                flipper_format_rewind(ff);
                if(flipper_format_read_float(ff, "LevelReference", reference, 3) &&
                   tilt_reference_valid(reference))
                    memcpy(s->reference, reference, sizeof(reference));
                flipper_format_rewind(ff);
                if(flipper_format_read_float(ff, "EdgeZero", edges, 4)) {
                    bool valid = true;
                    for(unsigned i = 0; i < 4; ++i)
                        if(!isfinite(edges[i]) || fabsf(edges[i]) > 45) valid = false;
                    if(valid) memcpy(s->edge_zero, edges, sizeof(edges));
                }
            }
        }
        flipper_format_file_close(ff);
    }
    flipper_format_free(ff);
    furi_string_free(header);
    furi_record_close(RECORD_STORAGE);
}

bool lrf_settings_save(const LrfSettings* s) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool saved = false;
    if(flipper_format_file_open_always(ff, SETTINGS_TEMP_PATH)) {
        uint32_t values[] = {s->speed, s->unit, s->scan_interval, s->sound, s->vibration};
        const char* keys[] = {"Speed", "Units", "ScanInterval", "Sound", "Vibration"};
        saved = flipper_format_write_header_cstr(ff, SETTINGS_HEADER, SETTINGS_VERSION);
        for(unsigned i = 0; i < COUNT_OF(values); ++i)
            saved = flipper_format_write_uint32(ff, keys[i], &values[i], 1) && saved;
        saved = flipper_format_write_float(ff, "LevelReference", s->reference, 3) && saved;
        saved = flipper_format_write_float(ff, "EdgeZero", s->edge_zero, 4) && saved;
        saved = flipper_format_file_close(ff) && saved;
        /* SDK rename replaces a closed destination. Incomplete writes never
         * replace the previous configuration; no power-loss atomicity assumed. */
        if(saved)
            saved = storage_common_rename(storage, SETTINGS_TEMP_PATH, SETTINGS_PATH) == FSE_OK;
    }
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);
    return saved;
}
