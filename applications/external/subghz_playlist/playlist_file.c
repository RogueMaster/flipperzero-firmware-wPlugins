#include <furi.h>

#include <storage/storage.h>
#include <flipper_format/flipper_format_i.h>
#include <toolbox/stream/file_stream.h>

#define HEAD_SIZE_MAX 4096

// flipper_format_read_string would wait forever for the end of a file on a card that is gone
bool playlist_read_item(FlipperFormat* format, FuriString* path) {
    Stream* stream = flipper_format_get_raw_stream(format);
    while(stream_read_line(stream, path)) {
        if(!furi_string_start_with_str(path, "sub:")) continue;
        furi_string_right(path, strlen("sub:"));
        furi_string_trim(path);
        return true;
    }
    return false;
}

// The keys are read from memory for the same reason
bool playlist_read_head(Storage* storage, const char* path, FlipperFormat* head, size_t* file_size) {
    Stream* file = file_stream_alloc(storage);
    bool read = false;
    if(file_stream_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        *file_size = stream_size(file);
        const size_t size = MIN(*file_size, (size_t)HEAD_SIZE_MAX);
        read = stream_copy(file, flipper_format_get_raw_stream(head), size) == size &&
               flipper_format_rewind(head);
    }
    stream_free(file);
    return read;
}

int playlist_count_playlist_items(Storage* storage, const char* file_path) {
    FlipperFormat* format = flipper_format_file_alloc(storage);
    if(!flipper_format_file_open_existing(format, file_path)) {
        flipper_format_free(format);
        return -1;
    }
    int count = 0;
    FuriString* data;
    data = furi_string_alloc();
    while(playlist_read_item(format, data)) {
        ++count;
    }
    if(!stream_eof(flipper_format_get_raw_stream(format))) count = -1; // read error
    flipper_format_file_close(format);
    flipper_format_free(format);
    furi_string_free(data);
    return count;
}
