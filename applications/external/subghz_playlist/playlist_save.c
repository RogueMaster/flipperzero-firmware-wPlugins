#include "playlist_save.h"

#include <furi.h>
#include <toolbox/stream/file_stream.h>

#define TAG "PlaylistSave"

typedef enum {
    CompareStart, // the first stream is the start of the second, or all of it
    CompareDifferent,
    CompareError,
} CompareResult;

static CompareResult compare_start(Stream* start, Stream* full) {
    uint8_t a[64];
    uint8_t b[sizeof(a)];
    if(stream_size(start) > stream_size(full)) return CompareDifferent;
    if(!stream_rewind(start) || !stream_rewind(full)) return CompareError;

    size_t left = stream_size(start);
    while(left > 0) {
        const size_t size = MIN(left, sizeof(a));
        if(stream_read(start, a, size) != size) return CompareError;
        if(stream_read(full, b, size) != size) return CompareError;
        if(memcmp(a, b, size) != 0) return CompareDifferent;
        left -= size;
    }
    return CompareStart;
}

// Reads the file back: a write error can go unreported. A bad file is removed, so that it can't be
// taken for a good one
static bool write_file(Storage* storage, const char* path, Stream* data) {
    const size_t size = stream_size(data);
    bool written = stream_rewind(data) &&
                   stream_save_to_file(data, storage, path, FSOM_CREATE_ALWAYS) == size;

    if(written) {
        Stream* file = file_stream_alloc(storage);
        written = file_stream_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
                  stream_size(file) == size && compare_start(file, data) == CompareStart;
        stream_free(file);
    }
    if(!written) {
        FURI_LOG_E(TAG, "Cannot write %s", path);
        storage_common_remove(storage, path);
    }
    return written;
}

bool playlist_save(Storage* storage, const char* path, Stream* data) {
    FuriString* tmp_path = furi_string_alloc_printf("%s.tmp", path);
    const char* tmp = furi_string_get_cstr(tmp_path);

    // If only the second write fails, playlist_save_recover finishes it from the copy
    const bool saved = write_file(storage, tmp, data) && write_file(storage, path, data);
    if(saved) storage_common_remove(storage, tmp);

    furi_string_free(tmp_path);
    return saved;
}

bool playlist_save_recover(Storage* storage, const char* path) {
    FuriString* tmp_path = furi_string_alloc_printf("%s.tmp", path);
    const char* tmp = furi_string_get_cstr(tmp_path);
    bool ready = true;

    if(storage_file_exists(storage, tmp)) {
        Stream* copy = file_stream_alloc(storage);
        Stream* file = file_stream_alloc(storage);

        CompareResult result = CompareError;
        if(file_stream_open(copy, tmp, FSAM_READ, FSOM_OPEN_EXISTING)) {
            if(file_stream_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
                result = compare_start(file, copy);
            } else if(!storage_file_exists(storage, path)) {
                result = CompareStart;
            }
        }
        stream_free(file);

        // A missing, cut off or fully saved file is the start of the copy: write it again. A
        // different one is from before the save, or was changed since: it is good, drop the copy.
        // On a read error keep both
        ready = result == CompareDifferent;
        if(result == CompareStart) {
            FURI_LOG_I(TAG, "Restoring %s", path);
            ready = write_file(storage, path, copy);
        }
        stream_free(copy);
        if(ready) storage_common_remove(storage, tmp);
    }

    furi_string_free(tmp_path);
    return ready;
}
