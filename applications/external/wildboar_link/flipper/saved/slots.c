#include "slots.h"
#include <furi.h>

SlotRead slot_read(File* file, const char* path, uint8_t* out, size_t capacity, size_t* count) {
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const FS_Error error = storage_file_get_error(file);
        storage_file_close(file);
        return error == FSE_NOT_EXIST ? SlotMissing : SlotUnavailable;
    }
    const uint64_t size = storage_file_size(file);
    if(!size || size > capacity) {
        const FS_Error error = storage_file_get_error(file);
        const bool closed = storage_file_close(file);
        return size > capacity || error != FSE_OK || !closed ? SlotUnavailable : SlotDamaged;
    }
    *count = storage_file_read(file, out, (size_t)size);
    return storage_file_close(file) && *count == size ? SlotReadOk : SlotUnavailable;
}

bool slot_write(const char* path, const uint8_t* data, size_t count) {
    if(!count) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const FS_Error directory = storage_common_mkdir(storage, WILDBOAR_DATA_DIR);
    bool success = false;
    if(directory == FSE_OK || directory == FSE_EXIST) {
        File* file = storage_file_alloc(storage);
        if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            success = storage_file_write(file, data, count) == count && storage_file_sync(file);
        }
        if(!storage_file_close(file)) success = false;
        storage_file_free(file);
    }
    furi_record_close(RECORD_STORAGE);
    return success;
}
