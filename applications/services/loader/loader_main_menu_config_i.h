#pragma once

// The loader and CFW Settings FAP share the parser without a firmware export.
#include "loader_menu.h"
#include <storage/storage.h>
#include <toolbox/crc32_calc.h>
#include <toolbox/stream/buffered_file_stream.h>
#include <string.h>

#define MAIN_MENU_STAGE  MAINMENU_APPS_PATH ".tmp"
#define MAIN_MENU_BACKUP MAINMENU_APPS_PATH ".bak"
#define MAIN_MENU_HEADER "MenuAppList Version 1"
#define MAIN_MENU_BEGIN  "# RM menu save"
#define MAIN_MENU_END    "# End MenuAppList"

typedef enum {
    MainMenuMissing,
    MainMenuValid,
    MainMenuRecovered,
    MainMenuPartial,
    MainMenuUnreadable,
    MainMenuUnsupported,
} MainMenuState;

typedef struct {
    MainMenuState state;
    uint32_t revision;
} MainMenuConfig;

typedef void (*MainMenuEntry)(FuriString* entry, void* context);

// Skip binary lines without putting a NUL in a FuriString. Preserve CRLF input.
static inline bool
    main_menu_line(Stream* stream, FuriString* line, bool* ended, bool* binary, uint32_t* revision) {
    furi_string_reset(line);
    *ended = false;
    *binary = false;
    bool read = false;
    uint8_t block[32];
    size_t count;
    while((count = stream_read(stream, block, sizeof(block))) != 0) {
        read = true;
        const uint8_t* lf = memchr(block, '\n', count);
        size_t used = lf ? (size_t)(lf - block) + 1 : count;
        if(revision) *revision = crc32_calc_buffer(*revision, block, used);
        for(size_t i = 0; i < used; i++) {
            uint8_t ch = block[i];
            if(!ch)
                *binary = true;
            else if(!*binary && ch != '\r' && ch != '\n')
                furi_string_push_back(line, ch);
        }
        if(lf) {
            *ended = count == used ||
                     stream_seek(stream, (int32_t)used - (int32_t)count, StreamOffsetFromCurrent);
            break;
        }
    }
    return read;
}

static inline void main_menu_legacy_alias(FuriString* line) {
    if(furi_string_equal(line, "RFID"))
        furi_string_set(line, "125 kHz RFID");
    else if(furi_string_equal(line, "SubGHz"))
        furi_string_set(line, "Sub-GHz");
    else if(furi_string_equal(line, "CFW"))
        furi_string_set(line, "CFW Settings");
}

static inline MainMenuConfig main_menu_read(
    Storage* storage,
    const char* path,
    MainMenuEntry emit,
    void* context,
    bool track_revision) {
    MainMenuConfig result = {.state = MainMenuUnreadable};
    Stream* stream = buffered_file_stream_alloc(storage);
    if(!buffered_file_stream_open(stream, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(buffered_file_stream_get_error(stream) == FSE_NOT_EXIST) result.state = MainMenuMissing;
        stream_free(stream);
        return result;
    }
    FuriString* line = furi_string_alloc();
    unsigned int version = 0;
    bool first = true;
    bool header = false;
    bool marked = false;
    bool footer = false;
    bool damaged = false;
    bool ended, binary;
    while(
        main_menu_line(stream, line, &ended, &binary, track_revision ? &result.revision : NULL)) {
        furi_string_trim(line);
        if(first) {
            first = false;
            header = !binary &&
                     sscanf(furi_string_get_cstr(line), "MenuAppList Version %5u", &version) == 1;
            if(header) {
                if(version > 1) break;
                continue;
            }
            if(furi_string_start_with(line, "MenuAppList")) continue;
        }
        if(binary || (marked && !ended)) {
            damaged = true;
            continue;
        }
        if(furi_string_empty(line)) continue;
        if(furi_string_equal(line, MAIN_MENU_BEGIN)) {
            marked = true;
        } else if(furi_string_equal(line, MAIN_MENU_END)) {
            footer = ended;
        } else if(!furi_string_start_with(line, "#")) {
            bool legacy_last = !ended && header && !marked &&
                               buffered_file_stream_get_error(stream) == FSE_OK &&
                               stream_eof(stream);
            if(ended || legacy_last) {
                if(footer) damaged = true;
                if(emit) {
                    if(version == 0) main_menu_legacy_alias(line);
                    emit(line, context);
                }
            }
        }
    }
    bool clean = buffered_file_stream_get_error(stream) == FSE_OK && stream_eof(stream);
    bool closed = buffered_file_stream_close(stream);
    if(header && version > 1)
        result.state = MainMenuUnsupported;
    else if(header && (!marked || footer) && !damaged && clean && closed)
        result.state = MainMenuValid;
    else if(!first || (clean && closed))
        result.state = MainMenuPartial;
    furi_string_free(line);
    stream_free(stream);
    return result;
}

// Choose a source before emitting entries, so a damaged file cannot mix with its backup.
static inline MainMenuConfig main_menu_config_load(
    Storage* storage,
    MainMenuEntry emit,
    void* context,
    bool track_revision) {
    MainMenuConfig config =
        main_menu_read(storage, MAINMENU_APPS_PATH, NULL, NULL, track_revision);
    const char* path = MAINMENU_APPS_PATH;
    if(config.state != MainMenuValid && config.state != MainMenuUnsupported) {
        MainMenuConfig backup =
            main_menu_read(storage, MAIN_MENU_BACKUP, NULL, NULL, track_revision);
        if(backup.state == MainMenuValid ||
           (backup.state == MainMenuPartial && config.state != MainMenuPartial)) {
            config = backup;
            path = MAIN_MENU_BACKUP;
            if(config.state == MainMenuValid) config.state = MainMenuRecovered;
        } else if(config.state == MainMenuMissing && backup.state != MainMenuMissing) {
            config = backup;
        }
    }
    if(emit && (config.state == MainMenuValid || config.state == MainMenuRecovered ||
                config.state == MainMenuPartial)) {
        MainMenuConfig actual = main_menu_read(storage, path, emit, context, track_revision);
        if(config.state == MainMenuRecovered && actual.state == MainMenuValid) {
            actual.state = MainMenuRecovered;
        }
        if(actual.state == MainMenuMissing) actual.state = MainMenuUnreadable;
        return actual;
    }
    return config;
}

static inline bool main_menu_config_use_defaults(MainMenuState state, size_t item_count) {
    return state == MainMenuMissing || state == MainMenuUnreadable ||
           state == MainMenuUnsupported || (state == MainMenuPartial && item_count == 0);
}

static inline bool main_menu_remove(Storage* storage, const char* path) {
    FS_Error error = storage_common_remove(storage, path);
    return error == FSE_OK || error == FSE_NOT_EXIST;
}

static inline bool main_menu_bytes(File* file, const char* bytes, size_t size, bool verify) {
    if(!verify) return storage_file_write(file, bytes, size) == size;
    char block[64];
    while(size) {
        size_t count = MIN(size, sizeof(block));
        if(storage_file_read(file, block, count) != count || memcmp(block, bytes, count))
            return false;
        bytes += count;
        size -= count;
    }
    return true;
}

static inline bool
    main_menu_stage(Storage* storage, const char* const* entries, size_t count, bool verify) {
    const char prefix[] = MAIN_MENU_HEADER "\n" MAIN_MENU_BEGIN "\n";
    const char suffix[] = MAIN_MENU_END "\n";
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(
        file,
        MAIN_MENU_STAGE,
        verify ? FSAM_READ : FSAM_WRITE,
        verify ? FSOM_OPEN_EXISTING : FSOM_CREATE_ALWAYS);
    if(ok) ok = main_menu_bytes(file, prefix, sizeof(prefix) - 1, verify);
    for(size_t i = 0; ok && i < count; i++) {
        const char* entry = entries[i];
        ok = entry && entry[0] && !strchr(entry, '\r') && !strchr(entry, '\n') &&
             main_menu_bytes(file, entry, strlen(entry), verify) &&
             main_menu_bytes(file, "\n", 1, verify);
    }
    if(ok) ok = main_menu_bytes(file, suffix, sizeof(suffix) - 1, verify);
    if(ok) ok = verify ? storage_file_eof(file) : storage_file_sync(file);
    if(!storage_file_close(file)) ok = false;
    storage_file_free(file);
    return ok;
}

static inline bool main_menu_whole(MainMenuState state) {
    return state == MainMenuValid || state == MainMenuRecovered;
}

static inline bool main_menu_config_save(
    Storage* storage,
    MainMenuConfig expected,
    const char* const* entries,
    size_t count) {
    MainMenuConfig selected = main_menu_config_load(storage, NULL, NULL, true);
    bool same_source = selected.state == expected.state ||
                       (main_menu_whole(selected.state) && main_menu_whole(expected.state));
    if(!same_source || selected.revision != expected.revision ||
       selected.state == MainMenuUnreadable || selected.state == MainMenuUnsupported)
        return false;

    MainMenuState primary = main_menu_read(storage, MAINMENU_APPS_PATH, NULL, NULL, false).state;
    if(primary == MainMenuUnreadable || primary == MainMenuUnsupported ||
       !main_menu_stage(storage, entries, count, false) ||
       !main_menu_stage(storage, entries, count, true))
        return false;

    // On this RM revision, a same-volume no-overwrite rename uses FatFs. Keep
    // the selected configuration recoverable during the two renames.
    if(primary != MainMenuMissing) {
        if(primary == MainMenuValid || selected.state == MainMenuPartial) {
            if(!main_menu_remove(storage, MAIN_MENU_BACKUP) ||
               storage_common_rename_safe(storage, MAINMENU_APPS_PATH, MAIN_MENU_BACKUP) !=
                   FSE_OK) {
                return false;
            }
        } else if(!main_menu_remove(storage, MAINMENU_APPS_PATH)) {
            return false;
        }
    }
    if(storage_common_rename_safe(storage, MAIN_MENU_STAGE, MAINMENU_APPS_PATH) == FSE_OK)
        return true;
    if(primary != MainMenuMissing)
        storage_common_rename_safe(storage, MAIN_MENU_BACKUP, MAINMENU_APPS_PATH);
    return false;
}

static inline bool main_menu_config_reset(Storage* storage) {
    MainMenuState primary = main_menu_read(storage, MAINMENU_APPS_PATH, NULL, NULL, false).state;
    MainMenuState backup = main_menu_read(storage, MAIN_MENU_BACKUP, NULL, NULL, false).state;
    const bool primary_last = primary == MainMenuValid ||
                              (primary == MainMenuPartial && backup != MainMenuValid);
    return main_menu_remove(storage, MAIN_MENU_STAGE) &&
           main_menu_remove(storage, primary_last ? MAIN_MENU_BACKUP : MAINMENU_APPS_PATH) &&
           main_menu_remove(storage, primary_last ? MAINMENU_APPS_PATH : MAIN_MENU_BACKUP);
}
