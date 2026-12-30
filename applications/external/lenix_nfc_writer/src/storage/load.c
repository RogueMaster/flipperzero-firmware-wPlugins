// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "load.h"
#include "import.h"
#include <storage/storage.h>
#include <string.h>

bool load_dump(const char* path, TagReading* output) {
    *output = (TagReading){0};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool success = false;
    TagReading candidate = {0};
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size && size <= MaxFileSize) {
            char* buffer = malloc(size + 1);
            if(buffer && storage_file_read(file, buffer, size) == size &&
               !memchr(buffer, 0, size)) {
                buffer[size] = 0;
                success = parse_dump(buffer, &candidate);
            }
            free(buffer);
        }
    }
    if(!storage_file_close(file)) success = false;
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(success) *output = candidate;
    return success;
}
