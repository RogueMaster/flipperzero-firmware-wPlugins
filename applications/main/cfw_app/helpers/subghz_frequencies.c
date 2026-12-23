#include "subghz_frequencies.h"

#include <furi.h>
#include <lib/flipper_format/flipper_format.h>
#include <lib/flipper_format/flipper_format_i.h>
#include <lib/subghz/subghz_setting.h>

// Leaves the read position after the header
static bool subghz_frequencies_load(FlipperFormat* setting, Storage* storage, const char* path) {
    Stream* stream = flipper_format_get_raw_stream(setting);
    if(!stream_load_from_file(stream, storage, path)) return false;

    // Keys are appended below, so the last line has to be complete
    uint8_t last = '\n';
    if(!stream_seek(stream, -1, StreamOffsetFromEnd) || stream_read(stream, &last, 1) != 1) {
        return false;
    }
    if(last != '\n' && !stream_write_char(stream, '\n')) return false;

    FuriString* type = furi_string_alloc();
    uint32_t version = 0;
    bool valid = flipper_format_rewind(setting) &&
                 flipper_format_read_header(setting, type, &version) &&
                 furi_string_equal(type, SUBGHZ_SETTING_FILE_TYPE) &&
                 version == SUBGHZ_SETTING_FILE_VERSION;
    furi_string_free(type);
    return valid;
}

static bool subghz_frequencies_replace(
    FlipperFormat* setting,
    const char* key,
    const uint32_t* frequencies,
    size_t count) {
    while(flipper_format_delete_key(setting, key))
        ;
    if(!flipper_format_seek_to_end(setting)) return false;
    for(size_t i = 0; i < count; i++) {
        if(!flipper_format_write_uint32(setting, key, &frequencies[i], 1)) return false;
    }
    return true;
}

bool subghz_frequencies_save(
    Storage* storage,
    const char* path,
    bool add_standard,
    const uint32_t* frequencies,
    size_t frequencies_count,
    const uint32_t* hopper_frequencies,
    size_t hopper_frequencies_count) {
    furi_check(storage);
    furi_check(path);

    // Edited in memory and written once: deleting a key in a file copies the rest of the file
    FlipperFormat* setting = flipper_format_string_alloc();
    Stream* stream = flipper_format_get_raw_stream(setting);
    bool saved = false;

    do {
        if(!subghz_frequencies_load(setting, storage, path)) {
            stream_clean(stream);
            if(!flipper_format_write_header_cstr(
                   setting, SUBGHZ_SETTING_FILE_TYPE, SUBGHZ_SETTING_FILE_VERSION))
                break;
        }

        if(!flipper_format_insert_or_update_bool(
               setting, "Add_standard_frequencies", &add_standard, 1))
            break;
        if(!subghz_frequencies_replace(setting, "Frequency", frequencies, frequencies_count))
            break;
        if(!subghz_frequencies_replace(
               setting, "Hopper_frequency", hopper_frequencies, hopper_frequencies_count))
            break;

        size_t size = stream_size(stream);
        if(!stream_rewind(stream)) break;
        saved = stream_save_to_file(stream, storage, path, FSOM_CREATE_ALWAYS) == size;
    } while(false);

    flipper_format_free(setting);
    return saved;
}
