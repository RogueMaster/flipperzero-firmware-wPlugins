#pragma once
// "Key: value" files like the Flipper's, read and written the same way: a key is looked for
// from where the last one was found on.
#include <storage/storage.h>

typedef struct {
    Storage* storage;
    FILE* file;
} FlipperFormat;

FlipperFormat* flipper_format_file_alloc(Storage* storage);
void flipper_format_free(FlipperFormat* format);
bool flipper_format_file_open_existing(FlipperFormat* format, const char* path);
bool flipper_format_file_open_always(FlipperFormat* format, const char* path);
bool flipper_format_file_close(FlipperFormat* format);
bool flipper_format_rewind(FlipperFormat* format);
bool flipper_format_key_exist(FlipperFormat* format, const char* key);
bool flipper_format_read_header(FlipperFormat* format, FuriString* type, uint32_t* version);
bool flipper_format_write_header_cstr(FlipperFormat* format, const char* type, uint32_t version);
bool flipper_format_read_uint32(
    FlipperFormat* format,
    const char* key,
    uint32_t* data,
    uint16_t size);
bool flipper_format_write_uint32(
    FlipperFormat* format,
    const char* key,
    const uint32_t* data,
    uint16_t size);
bool flipper_format_read_hex(FlipperFormat* format, const char* key, uint8_t* data, uint16_t size);
bool flipper_format_write_hex(
    FlipperFormat* format,
    const char* key,
    const uint8_t* data,
    uint16_t size);
