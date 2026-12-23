#include "layout_source_file.h"

#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <furi.h>
#include <stdint.h>
#include <toolbox/stream/stream.h>

struct LayoutSource {
    FlipperFormat* format;
    bool opened;
    size_t size;

    FuriString* value;
    bool stopped;
    size_t stop;
};

/* The stat's size, not the stream's size_t (file_stream.c:134): past 4 GB the reader's cap would
 * see its low bits. */
static size_t layout_source_file_size(Storage* storage, const char* path) {
    FileInfo info;

    if(storage_common_stat(storage, path, &info) != FSE_OK) {
        return 0;
    }

    return info.size > SIZE_MAX ? SIZE_MAX : (size_t)info.size;
}

/* A file that does not open is a source of no byte, so the reader rejects it by its own rule. */
LayoutSource* layout_source_file_alloc(Storage* storage, const char* path) {
    LayoutSource* source = malloc(sizeof(LayoutSource));
    source->format = flipper_format_file_alloc(storage);
    flipper_format_set_strict_mode(source->format, true);
    source->opened = flipper_format_file_open_existing(source->format, path);
    source->size = source->opened ? layout_source_file_size(storage, path) : 0;
    source->value = furi_string_alloc();
    source->stopped = false;

    return source;
}

/* The file is closed whatever the open answered (storage.h:80). */
void layout_source_file_free(LayoutSource* source) {
    furi_string_free(source->value);
    flipper_format_file_close(source->format);
    flipper_format_free(source->format);
    free(source);
}

size_t layout_source_size(const LayoutSource* source) {
    return source->size;
}

/* FlipperFormat answers a position and no line (flipper_format.h:225-241), so the line is counted
 * only when asked, a pass a file with no mistake never pays. It keeps a stream and a flag alone
 * (flipper_format.c:17-20), so the position put back lets a read follow, mid-file. */
size_t layout_source_line(const LayoutSource* source) {
    if(!source->stopped) {
        return 0;
    }

    Stream* stream = flipper_format_get_raw_stream(source->format);
    size_t position = stream_tell(stream);
    size_t line = 1;
    uint8_t buffer[64];

    if(!stream_rewind(stream)) {
        return 0;
    }

    for(size_t left = source->stop; left > 0;) {
        size_t count = stream_read(stream, buffer, left < sizeof(buffer) ? left : sizeof(buffer));

        if(count == 0) {
            break;
        }

        for(size_t i = 0; i < count; i++) {
            if(buffer[i] == '\n') {
                line++;
            }
        }

        left -= count;
    }

    stream_seek(stream, (int32_t)position, StreamOffsetFromStart);

    return line;
}

/* A strict string read fails alike at another key, at the end and on an empty value
 * (flipper_format_stream.c:76, :107-117, :197-231), so a read of no bytes asks first whether the
 * key is next (:353-366), and the position goes back for the read that follows. The probe stops
 * at another key's colon, a string read at its line's LF or the file's end (:76-82, :211-218). */
LayoutSourceRead layout_source_read(LayoutSource* source, const char* key, const char** value) {
    source->stopped = false;

    if(!source->opened) {
        return LayoutSourceReadEnd;
    }

    Stream* stream = flipper_format_get_raw_stream(source->format);
    size_t position = stream_tell(stream);
    bool next = flipper_format_read_hex(source->format, key, NULL, 0);
    bool end = stream_eof(stream);
    size_t stop = stream_tell(stream);

    if(!stream_seek(stream, (int32_t)position, StreamOffsetFromStart)) {
        return LayoutSourceReadEnd;
    }

    if(!next) {
        if(end) {
            return LayoutSourceReadEnd;
        }

        source->stopped = true;
        source->stop = stop;

        return LayoutSourceReadOther;
    }

    if(!flipper_format_read_string(source->format, key, source->value)) {
        furi_string_reset(source->value);
    }

    source->stopped = true;
    source->stop = stream_tell(stream);
    *value = furi_string_get_cstr(source->value);

    return LayoutSourceReadValue;
}
