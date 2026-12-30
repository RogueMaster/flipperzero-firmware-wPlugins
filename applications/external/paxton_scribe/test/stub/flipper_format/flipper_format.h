// The firmware's text format, read in order as its default mode does
#pragma once

#include <storage/storage.h>

typedef struct {
    Storage* storage;
    FILE* f;
} FlipperFormat;

static inline FlipperFormat* flipper_format_file_alloc(Storage* storage) {
    FlipperFormat* file = calloc(1, sizeof(FlipperFormat));
    file->storage = storage;
    return file;
}
static inline bool flipper_format_file_close(FlipperFormat* file) {
    if(!file->f) return false;
    fclose(file->f);
    file->f = NULL;
    return !file->storage->full;
}
static inline void flipper_format_free(FlipperFormat* file) {
    flipper_format_file_close(file);
    free(file);
}
static inline bool flipper_format_file_open_always(FlipperFormat* file, const char* path) {
    file->f = fopen(path, "wb");
    return file->f;
}
static inline bool flipper_format_file_open_existing(FlipperFormat* file, const char* path) {
    file->f = fopen(path, "rb");
    return file->f;
}

static inline bool stub_put(FlipperFormat* file, const char* before, const char* value) {
    if(!file->storage->full) fprintf(file->f, "%s %s\n", before, value);
    return true;
}
static inline bool
    flipper_format_write_string_cstr(FlipperFormat* file, const char* key, const char* value) {
    char before[40];
    snprintf(before, sizeof(before), "%s:", key);
    return stub_put(file, before, value);
}
static inline bool flipper_format_write_comment_cstr(FlipperFormat* file, const char* text) {
    return stub_put(file, "#", text);
}
static inline bool
    flipper_format_write_header_cstr(FlipperFormat* file, const char* type, uint32_t version) {
    char number[12];
    snprintf(number, sizeof(number), "%u", (unsigned)version);
    return flipper_format_write_string_cstr(file, "Filetype", type) &&
           flipper_format_write_string_cstr(file, "Version", number);
}
static inline bool flipper_format_write_hex(
    FlipperFormat* file,
    const char* key,
    const uint8_t* data,
    uint16_t size) {
    char text[300] = "";
    for(int i = 0; i < size; i++)
        sprintf(&text[strlen(text)], i ? " %02X" : "%02X", data[i]);
    return flipper_format_write_string_cstr(file, key, text);
}

static inline bool stub_get(FlipperFormat* file, const char* key, char* value) {
    char line[300];
    const size_t length = strlen(key);
    while(fgets(line, sizeof(line), file->f)) {
        line[strcspn(line, "\r\n")] = 0;
        if(strncmp(line, key, length) || line[length] != ':') continue;
        strcpy(value, &line[length + 2]);
        return true;
    }
    return false;
}
static inline bool
    flipper_format_read_string(FlipperFormat* file, const char* key, FuriString* value) {
    return stub_get(file, key, value->s);
}
static inline bool
    flipper_format_read_header(FlipperFormat* file, FuriString* type, uint32_t* version) {
    char number[300];
    if(!stub_get(file, "Filetype", type->s) || !stub_get(file, "Version", number)) return false;
    *version = atoi(number);
    return true;
}
static inline bool
    flipper_format_read_hex(FlipperFormat* file, const char* key, uint8_t* data, uint16_t size) {
    char text[300];
    if(!stub_get(file, key, text)) return false;
    char* at = text;
    for(int i = 0; i < size; i++) {
        char* end;
        data[i] = strtoul(at, &end, 16);
        if(end == at) return false;
        at = end;
    }
    return true;
}
