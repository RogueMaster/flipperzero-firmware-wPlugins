#include "vbe_storage.h"

#include <flipper_format/flipper_format.h>
#include <nfc/nfc_device.h>
#include <toolbox/path.h>
#include <stdio.h>
#include <string.h>

#define VBE_SETTINGS_PATH    APP_DATA_PATH("settings.txt")
#define VBE_SETTINGS_HEADER  "Value Block Editor settings"
#define VBE_SETTINGS_VERSION 1

#define VBE_KEY_STEP_INDEX "Step index"
#define VBE_KEY_CUSTOM     "Custom step"
#define VBE_KEY_KEY_FILE   "Key file"
#define VBE_KEY_SOUND      "Sound"

static const uint32_t vbe_step_presets[VBE_STEP_PRESET_COUNT] = {1, 10, 100, 1000};

void vbe_settings_init(VbeSettings* settings) {
    furi_assert(settings);
    settings->step_index = 0;
    settings->custom_step = VBE_STEP_DEFAULT_CUSTOM;
    settings->sound = true;
    settings->key_file = furi_string_alloc();
}

void vbe_settings_free(VbeSettings* settings) {
    furi_assert(settings);
    furi_string_free(settings->key_file);
    settings->key_file = NULL;
}

uint32_t vbe_settings_get_step(const VbeSettings* settings) {
    furi_assert(settings);
    if(settings->step_index < VBE_STEP_PRESET_COUNT) {
        return vbe_step_presets[settings->step_index];
    }
    return settings->custom_step;
}

bool vbe_settings_load(Storage* storage, VbeSettings* settings) {
    furi_assert(storage);
    furi_assert(settings);

    bool loaded = false;
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    FuriString* key_file = furi_string_alloc();

    do {
        if(!flipper_format_file_open_existing(ff, VBE_SETTINGS_PATH)) break;

        uint32_t version = 0;
        if(!flipper_format_read_header(ff, header, &version)) break;
        if(!furi_string_equal(header, VBE_SETTINGS_HEADER) || version != VBE_SETTINGS_VERSION) {
            break;
        }

        // Keys are read in the order they are written.
        uint32_t step_index = 0;
        if(flipper_format_read_uint32(ff, VBE_KEY_STEP_INDEX, &step_index, 1) &&
           step_index < VBE_STEP_INDEX_COUNT) {
            settings->step_index = (uint8_t)step_index;
        }

        uint32_t custom = 0;
        if(flipper_format_read_uint32(ff, VBE_KEY_CUSTOM, &custom, 1) && custom >= VBE_STEP_MIN &&
           custom <= VBE_STEP_MAX) {
            settings->custom_step = custom;
        }

        uint32_t sound = 1;
        if(flipper_format_read_uint32(ff, VBE_KEY_SOUND, &sound, 1)) {
            settings->sound = sound != 0;
        }

        if(flipper_format_read_string(ff, VBE_KEY_KEY_FILE, key_file)) {
            furi_string_set(settings->key_file, key_file);
        }

        loaded = true;
    } while(false);

    furi_string_free(key_file);
    furi_string_free(header);
    flipper_format_free(ff);
    return loaded;
}

// Replaces `path` with the finished `tmp` file.
// storage_common_rename() is NOT atomic on this firmware: it removes the destination, copies
// the source and then removes the source. So the old file is first moved to `<path>.bak` (a
// copy that only removes the original once it is complete), and nothing is deleted until the new
// file is in place:
//   - on failure the finished `tmp` is left on disk (never deleted here) and the old content is
//     put back from the .bak if the destination went missing;
//   - the .bak is removed only after success.
static bool vbe_replace_file(Storage* storage, const char* tmp, const char* path) {
    FuriString* bak = furi_string_alloc_printf("%s.bak", path);
    const char* bak_path = furi_string_get_cstr(bak);
    bool ok = false;
    bool have_bak = false;

    do {
        if(storage_file_exists(storage, path)) {
            if(storage_common_rename(storage, path, bak_path) != FSE_OK) break; // old file intact
            have_bak = true;
        }
        if(storage_common_rename(storage, tmp, path) != FSE_OK) {
            if(have_bak) storage_common_rename(storage, bak_path, path); // put the old one back
            break;
        }
        ok = true;
    } while(false);

    if(ok && have_bak) storage_common_remove(storage, bak_path);
    furi_string_free(bak);
    return ok;
}

bool vbe_settings_save(Storage* storage, const VbeSettings* settings) {
    furi_assert(storage);
    furi_assert(settings);

    bool saved = false;
    FlipperFormat* ff = flipper_format_file_alloc(storage);

    do {
        if(!storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX)) break;
        if(!flipper_format_file_open_always(ff, VBE_SETTINGS_PATH ".tmp")) break;
        if(!flipper_format_write_header_cstr(ff, VBE_SETTINGS_HEADER, VBE_SETTINGS_VERSION)) {
            break;
        }

        uint32_t step_index = settings->step_index;
        if(!flipper_format_write_uint32(ff, VBE_KEY_STEP_INDEX, &step_index, 1)) break;

        uint32_t custom = settings->custom_step;
        if(!flipper_format_write_uint32(ff, VBE_KEY_CUSTOM, &custom, 1)) break;

        uint32_t sound = settings->sound ? 1 : 0;
        if(!flipper_format_write_uint32(ff, VBE_KEY_SOUND, &sound, 1)) break;

        if(!furi_string_empty(settings->key_file)) {
            if(!flipper_format_write_string(ff, VBE_KEY_KEY_FILE, settings->key_file)) break;
        }

        saved = true;
    } while(false);

    flipper_format_free(ff); // closes the file
    if(saved) {
        // On failure the finished .tmp stays on disk.
        saved = vbe_replace_file(storage, VBE_SETTINGS_PATH ".tmp", VBE_SETTINGS_PATH);
    } else {
        storage_common_remove(storage, VBE_SETTINGS_PATH ".tmp"); // half written: useless
    }
    return saved;
}

VbeDumpLoadResult vbe_dump_load(const char* path, MfClassicData* out) {
    furi_assert(path);
    furi_assert(out);

    VbeDumpLoadResult result = VbeDumpLoadOk;
    NfcDevice* device = nfc_device_alloc();

    if(!nfc_device_load(device, path)) {
        result = VbeDumpLoadCannotRead;
    } else if(nfc_device_get_protocol(device) != NfcProtocolMfClassic) {
        result = VbeDumpLoadNotMfClassic;
    } else {
        const MfClassicData* data = nfc_device_get_data(device, NfcProtocolMfClassic);
        if(data->type == MfClassicType1k) {
            mf_classic_copy(out, data);
        } else if(data->type == MfClassicTypeMini) {
            result = VbeDumpLoadMini;
        } else {
            result = VbeDumpLoad4K;
        }
    }

    nfc_device_free(device);
    return result;
}

void vbe_dump_output_path(const char* in_path, FuriString* out_path) {
    FuriString* dir = furi_string_alloc();
    FuriString* name = furi_string_alloc();
    path_extract_dirname(in_path, dir);
    path_extract_filename_no_ext(in_path, name);

    const size_t len = furi_string_size(name);
    if(len > 4 && furi_string_cmp_str(name, "_vbe") != 0 &&
       strcmp(furi_string_get_cstr(name) + len - 4, "_vbe") == 0) {
        furi_string_left(name, len - 4);
    }
    furi_string_printf(
        out_path, "%s/%s_vbe.nfc", furi_string_get_cstr(dir), furi_string_get_cstr(name));

    furi_string_free(name);
    furi_string_free(dir);
}

bool vbe_dump_save(const MfClassicData* data, const char* path, bool* tmp_kept) {
    furi_assert(data);
    furi_assert(path);
    if(tmp_kept) *tmp_kept = false;
    // Save next to the target and swap, so a full SD card or a power cut while writing never
    // destroys the existing file.
    FuriString* tmp = furi_string_alloc_printf("%s.tmp", path);
    Storage* storage = furi_record_open(RECORD_STORAGE);

    NfcDevice* device = nfc_device_alloc();
    nfc_device_set_data(device, NfcProtocolMfClassic, data);
    bool ok = nfc_device_save(device, furi_string_get_cstr(tmp));
    nfc_device_free(device);

    if(ok) {
        ok = vbe_replace_file(storage, furi_string_get_cstr(tmp), path);
        // The complete new copy is still there as <path>.tmp: never delete it.
        if(!ok && tmp_kept) *tmp_kept = true;
    } else {
        storage_common_remove(storage, furi_string_get_cstr(tmp)); // half written: useless
    }

    furi_record_close(RECORD_STORAGE);
    furi_string_free(tmp);
    return ok;
}

#define VBE_LAYOUTS_PATH    APP_DATA_PATH("layouts.txt")
#define VBE_LAYOUTS_HEADER  "Value Block Editor layouts"
#define VBE_LAYOUTS_VERSION 1

uint8_t vbe_layouts_load(Storage* storage, VbeLayout* layouts) {
    uint8_t n = 0;
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    FuriString* name = furi_string_alloc();

    do {
        if(!flipper_format_file_open_existing(ff, VBE_LAYOUTS_PATH)) break;
        uint32_t version = 0;
        if(!flipper_format_read_header(ff, header, &version)) break;
        if(!furi_string_equal(header, VBE_LAYOUTS_HEADER) || version != VBE_LAYOUTS_VERSION) break;

        uint32_t count = 0;
        if(!flipper_format_read_uint32(ff, "Count", &count, 1)) break;
        if(count > VBE_LAYOUTS_MAX) count = VBE_LAYOUTS_MAX;

        char key[24];
        for(uint32_t i = 0; i < count; i++) {
            uint32_t v[6]; // sector, block, offset, length, LE, signed
            static const char* const names[6] = {
                "Sector", "Block", "Offset", "Length", "LE", "Signed"};
            snprintf(key, sizeof(key), "Name %lu", (unsigned long)i);
            if(!flipper_format_read_string(ff, key, name)) continue;
            bool ok = true;
            for(int k = 0; k < 6 && ok; k++) {
                snprintf(key, sizeof(key), "%s %lu", names[k], (unsigned long)i);
                ok = flipper_format_read_uint32(ff, key, &v[k], 1);
            }
            if(!ok) continue;

            VbeLayout L;
            memset(&L, 0, sizeof(L));
            snprintf(L.name, sizeof(L.name), "%s", furi_string_get_cstr(name));
            if(v[0] > 255 || v[1] > 255 || v[2] > 255 || v[3] > 255) continue;
            L.field.sector = v[0];
            L.field.block = v[1];
            L.field.offset = v[2];
            L.field.length = v[3];
            L.field.little_endian = v[4] != 0;
            L.field.is_signed = v[5] != 0;
            if(L.name[0] == '\0' || !vbe_field_is_valid(&L.field)) continue;
            layouts[n++] = L;
        }
    } while(false);

    furi_string_free(name);
    furi_string_free(header);
    flipper_format_free(ff);
    return n;
}

bool vbe_layouts_save(Storage* storage, const VbeLayout* layouts, uint8_t count) {
    bool saved = false;
    FlipperFormat* ff = flipper_format_file_alloc(storage);

    do {
        if(!storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX)) break;
        if(!flipper_format_file_open_always(ff, VBE_LAYOUTS_PATH ".tmp")) break;
        if(!flipper_format_write_header_cstr(ff, VBE_LAYOUTS_HEADER, VBE_LAYOUTS_VERSION)) break;
        uint32_t c = count;
        if(!flipper_format_write_uint32(ff, "Count", &c, 1)) break;

        bool ok = true;
        char key[24];
        for(uint8_t i = 0; i < count && ok; i++) {
            const VbeLayout* L = &layouts[i];
            snprintf(key, sizeof(key), "Name %u", i);
            ok = flipper_format_write_string_cstr(ff, key, L->name);
            const uint32_t v[6] = {
                L->field.sector,
                L->field.block,
                L->field.offset,
                L->field.length,
                L->field.little_endian,
                L->field.is_signed};
            static const char* const names[6] = {
                "Sector", "Block", "Offset", "Length", "LE", "Signed"};
            for(int k = 0; k < 6 && ok; k++) {
                snprintf(key, sizeof(key), "%s %u", names[k], i);
                ok = flipper_format_write_uint32(ff, key, &v[k], 1);
            }
        }
        saved = ok;
    } while(false);

    flipper_format_free(ff); // closes the file
    if(saved) {
        saved = vbe_replace_file(storage, VBE_LAYOUTS_PATH ".tmp", VBE_LAYOUTS_PATH);
    } else {
        storage_common_remove(storage, VBE_LAYOUTS_PATH ".tmp");
    }
    return saved;
}
