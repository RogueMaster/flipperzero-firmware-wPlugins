#include "rapid_file.h"
#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <toolbox/stream/buffered_file_stream.h>
#include <stdio.h>
#include <string.h>

#define RAPID_DIR       EXT_PATH("infrared")
#define RAPID_PATH_SIZE (sizeof(RAPID_DIR "/.ir") + RAPID_NAME_SIZE)

void rapid_file_suggest(Storage* storage, const RapidPreset* preset, char name[RAPID_NAME_SIZE]) {
    char path[RAPID_PATH_SIZE];
    for(unsigned n = 1; n <= 9999; ++n) {
        snprintf(name, RAPID_NAME_SIZE, "Rapid_%s_%02u", preset->tag, n);
        snprintf(path, sizeof(path), RAPID_DIR "/%s.ir", name);
        if(storage_common_stat(storage, path, NULL) != FSE_OK) break;
    }
}

bool rapid_file_valid_name(const char* name) {
    const char* allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";
    size_t length = strlen(name);
    return length > 0 && length < RAPID_NAME_SIZE && strspn(name, allowed) == length;
}

static bool rapid_file_write_signal(FlipperFormat* ff, const char* name, const RapidSignal* slot) {
    if(stream_write_cstring(flipper_format_get_raw_stream(ff), "#\n") != 2 ||
       !flipper_format_write_string_cstr(ff, "name", name)) {
        return false;
    }

    if(slot->type == RapidParsed) {
        const InfraredMessage* msg = &slot->message;
        // The STM32's little-endian byte order is also the Flipper IR file order.
        return flipper_format_write_string_cstr(ff, "type", "parsed") &&
               flipper_format_write_string_cstr(
                   ff, "protocol", infrared_get_protocol_name(msg->protocol)) &&
               flipper_format_write_hex(ff, "address", (const uint8_t*)&msg->address, 4) &&
               flipper_format_write_hex(ff, "command", (const uint8_t*)&msg->command, 4);
    }

    // A demodulating receiver cannot measure carrier frequency or duty cycle.
    const uint32_t frequency = INFRARED_COMMON_CARRIER_FREQUENCY;
    const float duty_cycle = INFRARED_COMMON_DUTY_CYCLE;
    return flipper_format_write_string_cstr(ff, "type", "raw") &&
           flipper_format_write_uint32(ff, "frequency", &frequency, 1) &&
           flipper_format_write_float(ff, "duty_cycle", &duty_cycle, 1) &&
           flipper_format_write_uint32(ff, "data", slot->raw.timings, slot->raw.count);
}

RapidFileResult rapid_file_save(Storage* storage, const RapidBatch* batch, const char* name) {
    if(!rapid_file_valid_name(name) || !rapid_batch_count(batch) ||
       !storage_simply_mkdir(storage, RAPID_DIR)) {
        return RapidFileError;
    }

    char path[RAPID_PATH_SIZE];
    snprintf(path, sizeof(path), RAPID_DIR "/%s.ir", name);
    FlipperFormat* ff = flipper_format_buffered_file_alloc(storage);
    Stream* stream = flipper_format_get_raw_stream(ff);
    // The buffered FlipperFormat open helper truncates files. Use exclusive creation instead.
    bool created = buffered_file_stream_open(stream, path, FSAM_READ_WRITE, FSOM_CREATE_NEW);
    RapidFileResult result = RapidFileError;
    bool ok = false;
    if(created) {
        ok = flipper_format_write_header_cstr(ff, "IR signals file", 1);
        for(size_t i = 0; ok && i < batch->preset->count; ++i) {
            if(batch->slots[i].type != RapidEmpty) {
                ok = rapid_file_write_signal(ff, batch->preset->buttons[i], &batch->slots[i]);
            }
        }
    } else if(buffered_file_stream_get_error(stream) == FSE_EXIST) {
        result = RapidFileExists;
    }

    // Storage requires a close even when opening failed.
    bool closed = flipper_format_buffered_file_close(ff);
    flipper_format_free(ff);
    if(created) {
        if(ok && closed) {
            result = RapidFileSaved;
        } else {
            storage_common_remove(storage, path);
        }
    }
    return result;
}
