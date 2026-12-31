#pragma once

#include <furi.h>
#include <storage/storage.h>
#include <toolbox/stream/buffered_file_stream.h>

/* Find the name of a station in the file of its region, made of "0x1234,name" lines.
 * The file is read through a 1 KB buffer instead of being kept in memory: some have hundreds of
 * stations. Each RENFE plugin gets its own copy of this function. */
static bool
    renfe_find_station(const char* region, uint16_t station_code, char* name, size_t name_size) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);
    FuriString* line =
        furi_string_alloc_printf("/ext/apps_assets/metroflip/renfe/stations/%s.txt", region);
    bool found = false;

    if(buffered_file_stream_open(
           stream, furi_string_get_cstr(line), FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(!found && stream_read_line(stream, line)) {
            furi_string_trim(line, "\r\n");
            const char* text = furi_string_get_cstr(line);
            char* code_end;
            // Comments start with a #, so they have no code
            if(strtoul(text, &code_end, 16) == station_code && *code_end == ',') {
                strlcpy(name, code_end + 1, name_size);
                found = true;
            }
        }
    }

    furi_string_free(line);
    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    return found;
}
