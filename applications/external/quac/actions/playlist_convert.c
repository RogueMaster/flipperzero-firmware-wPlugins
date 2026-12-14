#include "playlist_convert.h"
#include "playlist_limits.h"
#include "quac.h"

#include <toolbox/path.h>
#include <toolbox/stream/file_stream.h>

bool playlist_convert_text(void* context, FuriString* source, FuriString* error) {
    App* app = context;
    furi_string_reset(error);
    FuriString* name = furi_string_alloc();
    path_extract_filename(source, name, true);
    if(furi_string_size(name) > MAX_NAME_LEN - 8) furi_string_left(name, MAX_NAME_LEN - 8);
    if(furi_string_empty(name)) furi_string_set_str(name, "Playlist");
    FuriString* unique_name = furi_string_alloc();
    storage_get_next_filename(
        app->storage,
        furi_string_get_cstr(app->items_view->path),
        furi_string_get_cstr(name),
        ".qpl",
        unique_name,
        MAX_NAME_LEN);
    FuriString* destination = furi_string_alloc_printf(
        "%s/%s.qpl",
        furi_string_get_cstr(app->items_view->path),
        furi_string_get_cstr(unique_name));
    furi_string_free(unique_name);
    furi_string_free(name);

    FuriString* directory = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(source), directory);
    FuriString* line = furi_string_alloc();
    FuriString* signal = furi_string_alloc();
    Stream* input = file_stream_alloc(app->storage);
    File* output = storage_file_alloc(app->storage);
    bool created = false;
    size_t line_number = 0;
    size_t entries = 0;
    size_t output_bytes = 0;
    do {
        if(!file_stream_open(input, furi_string_get_cstr(source), FSAM_READ, FSOM_OPEN_EXISTING)) {
            furi_string_set_str(error, "Could not read playlist.");
            break;
        }
        if(stream_size(input) > PLAYLIST_MAX_BYTES) {
            furi_string_set_str(error, PLAYLIST_LIMIT_ERROR);
            break;
        }
        created = storage_file_open(
            output, furi_string_get_cstr(destination), FSAM_WRITE, FSOM_CREATE_NEW);
        if(!created) {
            furi_string_set_str(error, "Could not create converted playlist.");
            break;
        }
        while(stream_read_line(input, line)) {
            ++line_number;
            if(line_number == 1 && furi_string_start_with_str(line, "\xEF\xBB\xBF")) {
                furi_string_right(line, 3);
            }
            furi_string_trim(line);
            if(furi_string_empty(line) || furi_string_start_with_str(line, "#")) continue;
            // The reference app writes "sub: <path>"; older lists contain bare paths.
            if(furi_string_start_with_str(line, "sub:")) {
                furi_string_right(line, 4);
                furi_string_trim(line);
            }
            if(furi_string_start_with_str(line, "\"") && furi_string_end_with_str(line, "\"") &&
               furi_string_size(line) >= 2) {
                furi_string_mid(line, 1, furi_string_size(line) - 2);
            }
            const char* path = furi_string_get_cstr(line);
            if(!*path || strlen(path) != furi_string_size(line) ||
               strcspn(path, "\"\r\n") != strlen(path) ||
               !furi_string_end_with_str(line, ".sub")) {
                furi_string_printf(
                    error, "Invalid Sub-GHz entry\non line %u.", (unsigned)line_number);
                break;
            }
            if(path[0] == '/') {
                furi_string_set(signal, line);
            } else {
                furi_string_printf(signal, "%s/%s", furi_string_get_cstr(directory), path);
            }
            if(!storage_file_exists(app->storage, furi_string_get_cstr(signal))) {
                furi_string_printf(
                    error, "Signal file missing\non line %u.", (unsigned)line_number);
                break;
            }
            const char* text = furi_string_get_cstr(signal);
            furi_string_printf(line, strchr(text, ' ') ? "\"%s\"\n" : "%s\n", text);
            size_t length = furi_string_size(line);
            if(entries >= PLAYLIST_MAX_ENTRIES || length > PLAYLIST_MAX_BYTES - output_bytes) {
                furi_string_set_str(error, PLAYLIST_LIMIT_ERROR);
                break;
            }
            if(storage_file_write(output, furi_string_get_cstr(line), length) != length) {
                furi_string_set_str(error, "Could not write converted playlist.");
                break;
            }
            ++entries;
            output_bytes += length;
        }
        if(!furi_string_empty(error)) break;
        if(file_stream_get_error(input) != FSE_OK) {
            furi_string_set_str(error, "Error reading playlist.");
        } else if(!entries) {
            furi_string_set_str(error, "Playlist has no signals.");
        } else if(!storage_file_sync(output)) {
            furi_string_set_str(error, "Could not save converted playlist.");
        }
    } while(false);

    file_stream_close(input);
    stream_free(input);
    bool closed = storage_file_close(output);
    storage_file_free(output);
    if(created && !closed && furi_string_empty(error)) {
        furi_string_set_str(error, "Could not save converted playlist.");
    }
    bool success = furi_string_empty(error);
    if(created && !success) storage_common_remove(app->storage, furi_string_get_cstr(destination));
    furi_string_free(destination);
    furi_string_free(directory);
    furi_string_free(line);
    furi_string_free(signal);
    return success;
}
