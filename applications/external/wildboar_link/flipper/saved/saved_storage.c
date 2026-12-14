#include "saved_storage.h"
#include <furi.h>
#include <stdio.h>
#include <stdlib.h>

static const char* const paths[] = {WILDBOAR_DATA_DIR "/saved.a", WILDBOAR_DATA_DIR "/saved.b"};

static SlotRead read_slot(File* file, const char* path, SavedData* data, uint8_t* buffer) {
    size_t count = 0;
    const SlotRead result = slot_read(file, path, buffer, SavedFileMax, &count);
    if(result != SlotReadOk) return result;
    if(count >= 5 && !memcmp(buffer, "WBDA", 4) && buffer[4] > SavedFormat) return SlotUnavailable;
    return saved_data_decode(data, buffer, count) ? SlotReadOk : SlotDamaged;
}

SlotRead saved_storage_load(SavedData* data, uint8_t* slot) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    SavedData* other = malloc(sizeof(*other));
    uint8_t* bytes = malloc(SavedFileMax);
    saved_data_default(data);
    *slot = 1;
    SlotRead first = SlotUnavailable, second = SlotUnavailable;
    if(other && bytes) {
        first = read_slot(file, paths[0], data, bytes);
        second = read_slot(file, paths[1], other, bytes);
        const uint32_t distance = second == SlotReadOk ? other->generation - data->generation : 0;
        if(second == SlotReadOk &&
           (first != SlotReadOk || (distance && distance < UINT32_C(0x80000000)))) {
            *data = *other;
            first = SlotReadOk;
        } else if(first == SlotReadOk) {
            *slot = second == SlotUnavailable ? SlotReadOnly : 0;
        }
    }
    free(bytes);
    free(other);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(first == SlotReadOk) return SlotReadOk;
    if(first == SlotUnavailable || second == SlotUnavailable) return SlotUnavailable;
    if(first == SlotDamaged || second == SlotDamaged) return SlotDamaged;
    return SlotMissing;
}

bool saved_storage_write(SavedData* data, uint8_t* slot) {
    if(*slot > 1) return false;
    uint8_t* bytes = malloc(SavedFileMax);
    if(!bytes) return false;
    const uint8_t next = 1 - *slot;
    const uint32_t previous = data->generation++;
    const size_t count = saved_data_encode(data, bytes);
    const bool success = slot_write(paths[next], bytes, count);
    if(success)
        *slot = next;
    else
        data->generation = previous;
    free(bytes);
    return success;
}

const char* saved_log_name(uint8_t kind) {
    static const char* const names[] = {
        "Unknown",
        "Wi-Fi scan",
        "BLE scan",
        "mDNS",
        "Ping",
        "DNS",
        "TCP",
        "HTTP",
        "HTTPS",
        "Signal",
        "Wi-Fi join"};
    return kind <= SavedLogKindMax ? names[kind] : names[0];
}

bool saved_storage_export(const SavedData* data, uint32_t timestamp) {
    if(!data->journal_count) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const FS_Error directory = storage_common_mkdir(storage, WILDBOAR_DATA_DIR);
    File* file = storage_file_alloc(storage);
    char path[sizeof(WILDBOAR_DATA_DIR) + 35];
    bool opened = false;
    if(directory == FSE_OK || directory == FSE_EXIST) {
        for(unsigned i = 0; i < 100; ++i) {
            snprintf(
                path,
                sizeof(path),
                WILDBOAR_DATA_DIR "/journal_%lu_%02u.csv",
                (unsigned long)timestamp,
                i);
            opened = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW);
            if(opened) break;
            const FS_Error error = storage_file_get_error(file);
            storage_file_close(file);
            if(error != FSE_EXIST) break;
        }
    }
    bool success = opened;
    if(opened) {
        static const char header[] = "format,id,timestamp,event,result,value,elapsed_ms\n";
        success = storage_file_write(file, header, sizeof(header) - 1) == sizeof(header) - 1;
        for(uint8_t i = 0; success && i < data->journal_count; ++i) {
            const SavedLog* entry = saved_log_at(data, i);
            char timestamp_text[12] = "";
            if(entry->timestamp)
                snprintf(
                    timestamp_text, sizeof(timestamp_text), "%lu", (unsigned long)entry->timestamp);
            char row[80];
            const int n = snprintf(
                row,
                sizeof(row),
                "%u,%lu,%s,%s,%u,%u,%u\n",
                SavedFormat,
                (unsigned long)entry->id,
                timestamp_text,
                saved_log_name(entry->kind),
                entry->status,
                entry->value,
                entry->elapsed);
            success = n > 0 && (size_t)n < sizeof(row) &&
                      storage_file_write(file, row, (size_t)n) == (size_t)n;
        }
        if(success) success = storage_file_sync(file);
        if(!storage_file_close(file)) success = false;
        if(!success) storage_common_remove(storage, path);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return success;
}
