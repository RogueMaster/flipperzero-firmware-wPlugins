#include "lbj_settings.h"

#include "lbj_radio.h"

#include <furi.h>
#include <flipper_format/flipper_format.h>

#define TAG "LbjSettings"

#define SETTINGS_PATH      APP_DATA_PATH("settings.txt")
#define SETTINGS_FILE_TYPE "LBJ Receiver Settings"
#define SETTINGS_VERSION   1

void lbj_settings_load(Storage* storage, LbjSettings* settings) {
    *settings = (LbjSettings){
        .profile = LbjRadioProfileNarrow,
        .trim_khz = 0,
        .sound = true,
        .vibro = true,
        .log = true,
        .english = false,
    };

    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* file_type = furi_string_alloc();
    do {
        uint32_t version;
        if(!flipper_format_file_open_existing(file, SETTINGS_PATH)) break;
        if(!flipper_format_read_header(file, file_type, &version)) break;
        if(furi_string_cmp_str(file_type, SETTINGS_FILE_TYPE) != 0) break;
        if(version != SETTINGS_VERSION) break;

        uint32_t profile;
        if(flipper_format_read_uint32(file, "Profile", &profile, 1) &&
           profile < LbjRadioProfileCount) {
            settings->profile = (uint8_t)profile;
        }
        int32_t trim;
        if(flipper_format_read_int32(file, "Trim", &trim, 1) && trim >= -LBJ_TRIM_MAX_KHZ &&
           trim <= LBJ_TRIM_MAX_KHZ) {
            settings->trim_khz = (int8_t)trim;
        }
        flipper_format_read_bool(file, "Sound", &settings->sound, 1);
        flipper_format_read_bool(file, "Vibro", &settings->vibro, 1);
        flipper_format_read_bool(file, "Log", &settings->log, 1);
        flipper_format_read_bool(file, "English", &settings->english, 1);
    } while(false);
    furi_string_free(file_type);
    flipper_format_free(file);
}

bool lbj_settings_save(Storage* storage, const LbjSettings* settings) {
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool ok = false;
    do {
        uint32_t profile = settings->profile;
        int32_t trim = settings->trim_khz;
        if(!flipper_format_file_open_always(file, SETTINGS_PATH)) break;
        if(!flipper_format_write_header_cstr(file, SETTINGS_FILE_TYPE, SETTINGS_VERSION)) break;
        if(!flipper_format_write_uint32(file, "Profile", &profile, 1)) break;
        if(!flipper_format_write_int32(file, "Trim", &trim, 1)) break;
        if(!flipper_format_write_bool(file, "Sound", &settings->sound, 1)) break;
        if(!flipper_format_write_bool(file, "Vibro", &settings->vibro, 1)) break;
        if(!flipper_format_write_bool(file, "Log", &settings->log, 1)) break;
        if(!flipper_format_write_bool(file, "English", &settings->english, 1)) break;
        ok = true;
    } while(false);
    flipper_format_free(file);

    if(!ok) FURI_LOG_W(TAG, "Could not save the settings");
    return ok;
}
