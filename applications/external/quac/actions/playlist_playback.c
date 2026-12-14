// Quac playlists contain one signal path (optionally quoted) or "pause <ms>" per line.
#include <toolbox/args.h>
#include <toolbox/path.h>
#include <toolbox/stream/file_stream.h>

#include "action_i.h"
#include "playlist_limits.h"
#include "playlist_playback.h"
#include "quac.h"

static bool playlist_cancelled(const atomic_bool* cancel) {
    return cancel && atomic_load(cancel);
}

// Read sequentially without a seek per line or an unbounded stream_read_line allocation.
// Large playlists still work. Only a single action line needs to fit in memory.
typedef struct {
    Stream* file;
    size_t next;
    size_t size;
    uint8_t data[256];
} PlaylistReader;

static bool playlist_next(
    PlaylistReader* reader,
    FuriString* line,
    FuriString* error,
    const atomic_bool* cancel) {
    furi_string_reset(line);
    bool comment = false;
    for(;;) {
        if(reader->next == reader->size) {
            if(playlist_cancelled(cancel)) return false;
            reader->next = 0;
            reader->size = stream_read(reader->file, reader->data, sizeof(reader->data));
            if(file_stream_get_error(reader->file) != FSE_OK) {
                ACTION_SET_ERROR("Error reading playlist");
                return false;
            }
            if(!reader->size) break;
        }

        char c = reader->data[reader->next++];
        if(c == '\n') {
            if(!furi_string_empty(line)) break;
            comment = false;
        } else if(!comment && c != '\r') {
            if(furi_string_empty(line)) {
                if(c == ' ' || c == '\t') continue;
                if(c == '#') {
                    comment = true;
                    continue;
                }
            }
            if(!c || furi_string_size(line) >= PLAYLIST_MAX_BYTES) {
                ACTION_SET_ERROR("Invalid or oversized\nplaylist entry");
                return false;
            }
            furi_string_push_back(line, c);
        }
    }
    furi_string_trim(line);
    return !furi_string_empty(line);
}

static void playlist_signal(App* app, FuriString* path, const char* args, FuriString* error) {
    char ext[MAX_EXT_LEN] = {0};
    path_extract_extension(path, ext, sizeof(ext));
    void (*play)(void*, const FuriString*, FuriString*);
    uint32_t* duration;
    if(!strcmp(ext, ".sub")) {
        play = action_subghz_tx;
        duration = &app->settings.subghz_duration;
    } else if(!strcmp(ext, ".rfid")) {
        play = action_rfid_tx;
        duration = &app->settings.rfid_duration;
    } else if(!strcmp(ext, ".nfc")) {
        play = action_nfc_tx;
        duration = &app->settings.nfc_duration;
    } else if(!strcmp(ext, ".ibtn")) {
        play = action_ibutton_tx;
        duration = &app->settings.ibutton_duration;
    } else if(!strcmp(ext, ".picopass")) {
        play = action_picopass_tx;
        duration = &app->settings.picopass_duration;
    } else if(!strcmp(ext, ".ir")) {
        action_ir_tx(app, path, error);
        return;
    } else if(!strcmp(ext, ".qpl")) {
        ACTION_SET_ERROR("Playlist: Can't call playlist from playlist");
        return;
    } else {
        ACTION_SET_ERROR("Playlist: Unknown file/command! %s", furi_string_get_cstr(path));
        return;
    }

    // An optional override applies to this entry only, even if playback fails.
    uint32_t original = *duration;
    if(*args && !playlist_parse_number(args, duration)) {
        ACTION_SET_ERROR("Playlist: Invalid signal duration");
        return;
    }
    play(app, path, error);
    *duration = original;
}

static bool playlist_parse_entry(
    FuriString* line,
    FuriString* entry,
    const char* directory,
    uint32_t* pause,
    FuriString* error) {
    // Older SDKs do not check for a missing closing quote.
    if(furi_string_get_char(line, 0) == '"' &&
       (furi_string_size(line) < 2 ||
        furi_string_search_char(line, '"', 1) == FURI_STRING_FAILURE)) {
        ACTION_SET_ERROR("Playlist: Missing closing quote in signal path");
        return false;
    }
    if(!args_read_probably_quoted_string_and_trim(line, entry) || furi_string_empty(entry)) {
        ACTION_SET_ERROR("Playlist: Invalid signal path");
        return false;
    }
    // Strip comments only after extracting the path, which may itself contain '#'.
    size_t comment = furi_string_search_char(line, '#', 0);
    if(comment != FURI_STRING_FAILURE) {
        furi_string_left(line, comment);
        furi_string_trim(line);
    }
    if(furi_string_cmpi_str(entry, "pause") == 0) {
        *pause = playlist_positive_number(furi_string_get_cstr(line));
        if(!*pause) {
            ACTION_SET_ERROR("Playlist: Invalid or missing pause time");
            return false;
        }
        furi_string_printf(entry, "Pause %lu ms", (unsigned long)*pause);
    } else if(furi_string_get_char(entry, 0) != '/') {
        furi_string_replace_at(entry, 0, 0, directory);
    }
    return true;
}

void action_qpl_repeat_tx(
    void* context,
    const FuriString* path,
    FuriString* error,
    uint32_t count,
    const atomic_bool* cancel,
    PlaylistPlaybackCallback callback,
    void* callback_context) {
    App* app = context;
    if(playlist_cancelled(cancel) || !furi_string_empty(error)) return;

    PlaylistReader reader = {.file = file_stream_alloc(app->storage)};
    FuriString* line = furi_string_alloc();
    FuriString* entry = furi_string_alloc();
    FuriString* directory = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(path), directory);
    furi_string_push_back(directory, '/');
    uint32_t total = 0;
    if(!file_stream_open(reader.file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        ACTION_SET_ERROR("Could not open playlist");
    } else if(callback) {
        // Count once for the progress bar, even when repeating indefinitely.
        while(playlist_next(&reader, line, error, cancel))
            ++total;
    }

    bool needs_rewind = callback != NULL;
    while(!playlist_cancelled(cancel) && furi_string_empty(error)) {
        if(needs_rewind && !stream_rewind(reader.file)) {
            ACTION_SET_ERROR("Could not rewind playlist");
            break;
        }
        needs_rewind = true;
        uint32_t index = 0;
        if(callback) callback(callback_context, PlaylistPlaybackPass, NULL, 0, total);
        while(!playlist_cancelled(cancel) && playlist_next(&reader, line, error, cancel)) {
            uint32_t ms = 0;
            if(!playlist_parse_entry(line, entry, furi_string_get_cstr(directory), &ms, error))
                break;
            ++index;
            if(callback) {
                callback(
                    callback_context,
                    PlaylistPlaybackEntry,
                    furi_string_get_cstr(entry),
                    index,
                    total);
            }
            if(playlist_cancelled(cancel)) break;
            if(ms) {
                while(ms && !playlist_cancelled(cancel)) {
                    uint32_t interval = MIN(ms, 50U);
                    furi_delay_ms(interval);
                    ms -= interval;
                }
                if(playlist_cancelled(cancel)) break;
            } else {
                playlist_signal(app, entry, furi_string_get_cstr(line), error);
                if(!furi_string_empty(error)) break;
            }
            if(callback) callback(callback_context, PlaylistPlaybackEntryDone, NULL, index, total);
        }

        if(playlist_cancelled(cancel) || !furi_string_empty(error)) break;
        if(!index) {
            ACTION_SET_ERROR("Playlist has no actions");
            break;
        }
        if(count && --count == 0) break;
    }

    file_stream_close(reader.file);
    stream_free(reader.file);
    furi_string_free(directory);
    furi_string_free(entry);
    furi_string_free(line);
}
