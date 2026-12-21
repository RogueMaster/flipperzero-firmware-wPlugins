#include "signalmon_save.h"
#include "signalmon_game.h"

#include <furi.h>
#include <storage/storage.h>
#include <string.h>

#define SIGNALMON_DATA_DIR    APP_DATA_PATH("")
#define SIGNALMON_SAVE_PATH   APP_DATA_PATH("save.dat")
#define SIGNALMON_TMP_PATH    APP_DATA_PATH("save.tmp")
#define SIGNALMON_BAK_PATH    APP_DATA_PATH("save.bak")
#define SIGNALMON_V1_BAK_PATH APP_DATA_PATH("save_v1.bak")
#define SIGNALMON_V2_BAK_PATH APP_DATA_PATH("save_v2.bak")

static bool read_file_exact(Storage* storage, const char* path, void* out, size_t expected_size) {
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size == expected_size) {
            size_t total = 0;
            uint8_t* ptr = (uint8_t*)out;
            while(total < expected_size) {
                size_t chunk = expected_size - total;
                if(chunk > 512) chunk = 512;
                uint16_t got = storage_file_read(file, ptr + total, (uint16_t)chunk);
                if(got == 0) break;
                total += got;
            }
            if(total == expected_size) ok = true;
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    return ok;
}

static bool read_save_file(
    Storage* storage,
    const char* path,
    SignalmonSaveData* out,
    bool* was_v1_out,
    bool* was_v2_out) {
    if(was_v1_out) *was_v1_out = false;
    if(was_v2_out) *was_v2_out = false;
    if(read_file_exact(storage, path, out, sizeof(SignalmonSaveData)) &&
       signalmon_save_validate(out)) {
        return true;
    }
    /* Attempt safe v2 -> v3 migration. */
    SignalmonSaveDataV2* v2 = malloc(sizeof(SignalmonSaveDataV2));
    if(v2) {
        if(read_file_exact(storage, path, v2, sizeof(SignalmonSaveDataV2)) &&
           signalmon_save_v2_validate(v2)) {
            signalmon_save_migrate_v2(v2, out);
            if(was_v2_out) *was_v2_out = true;
            free(v2);
            return true;
        }
        free(v2);
    }
    /* Attempt safe v1 -> v3 migration. */
    SignalmonSaveDataV1* v1 = malloc(sizeof(SignalmonSaveDataV1));
    if(!v1) return false;
    bool ok = false;
    if(read_file_exact(storage, path, v1, sizeof(SignalmonSaveDataV1)) &&
       signalmon_save_v1_validate(v1)) {
        signalmon_save_migrate_v1(v1, out);
        if(was_v1_out) *was_v1_out = true;
        ok = true;
    }
    free(v1);
    return ok;
}

SignalmonSaveStatus signalmon_save_load(SignalmonSaveData* save) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) return SignalmonSaveStatusNoSD;

    if(storage_sd_status(storage) != FSE_OK) {
        furi_record_close(RECORD_STORAGE);
        return SignalmonSaveStatusNoSD;
    }

    storage_common_mkdir(storage, SIGNALMON_DATA_DIR);

    SignalmonSaveData* tmp = malloc(sizeof(SignalmonSaveData));
    if(!tmp) {
        furi_record_close(RECORD_STORAGE);
        return SignalmonSaveStatusCorrupt;
    }

    SignalmonSaveStatus status = SignalmonSaveStatusNotFound;
    bool primary_exists = storage_common_exists(storage, SIGNALMON_SAVE_PATH);
    bool bak_exists = storage_common_exists(storage, SIGNALMON_BAK_PATH);
    bool was_v1 = false;
    bool was_v2 = false;

    if(primary_exists && read_save_file(storage, SIGNALMON_SAVE_PATH, tmp, &was_v1, &was_v2)) {
        *save = *tmp;
        if(was_v1) {
            /* Keep an untouched backup copy of the original v1 save. */
            if(!storage_common_exists(storage, SIGNALMON_V1_BAK_PATH)) {
                storage_common_copy(storage, SIGNALMON_SAVE_PATH, SIGNALMON_V1_BAK_PATH);
            }
            status = SignalmonSaveStatusMigratedV1;
        } else if(was_v2) {
            if(!storage_common_exists(storage, SIGNALMON_V2_BAK_PATH)) {
                storage_common_copy(storage, SIGNALMON_SAVE_PATH, SIGNALMON_V2_BAK_PATH);
            }
            status = SignalmonSaveStatusMigratedV2;
        } else {
            status = SignalmonSaveStatusOk;
        }
    } else if(bak_exists && read_save_file(storage, SIGNALMON_BAK_PATH, tmp, &was_v1, &was_v2)) {
        *save = *tmp;
        if(was_v1) {
            if(!storage_common_exists(storage, SIGNALMON_V1_BAK_PATH)) {
                storage_common_copy(storage, SIGNALMON_BAK_PATH, SIGNALMON_V1_BAK_PATH);
            }
            status = SignalmonSaveStatusMigratedV1;
        } else if(was_v2) {
            if(!storage_common_exists(storage, SIGNALMON_V2_BAK_PATH)) {
                storage_common_copy(storage, SIGNALMON_BAK_PATH, SIGNALMON_V2_BAK_PATH);
            }
            status = SignalmonSaveStatusMigratedV2;
        } else {
            status = SignalmonSaveStatusRecoveredBackup;
        }
    } else if(primary_exists || bak_exists) {
        status = SignalmonSaveStatusCorrupt;
    }

    free(tmp);
    furi_record_close(RECORD_STORAGE);
    return status;
}

SignalmonSaveStatus signalmon_save_write(SignalmonSaveData* save) {
    signalmon_save_finalize(save);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) return SignalmonSaveStatusNoSD;

    if(storage_sd_status(storage) != FSE_OK) {
        furi_record_close(RECORD_STORAGE);
        return SignalmonSaveStatusNoSD;
    }

    storage_common_mkdir(storage, SIGNALMON_DATA_DIR);

    /* Check free space before writing (require at least 2x save size). */
    uint64_t total_space = 0;
    uint64_t free_space = 0;
    if(storage_common_fs_info(storage, "/ext", &total_space, &free_space) == FSE_OK) {
        if(free_space < (uint64_t)sizeof(SignalmonSaveData) * 2ULL) {
            furi_record_close(RECORD_STORAGE);
            return SignalmonSaveStatusFull;
        }
    }

    File* file = storage_file_alloc(storage);
    bool write_ok = false;

    if(storage_file_open(file, SIGNALMON_TMP_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        const uint8_t* ptr = (const uint8_t*)save;
        size_t total = 0;
        write_ok = true;
        while(total < sizeof(SignalmonSaveData)) {
            size_t chunk = sizeof(SignalmonSaveData) - total;
            if(chunk > 512) chunk = 512;
            uint16_t wrote = storage_file_write(file, ptr + total, (uint16_t)chunk);
            if(wrote != (uint16_t)chunk) {
                write_ok = false;
                break;
            }
            total += wrote;
        }
        storage_file_sync(file);
        storage_file_close(file);
    }
    storage_file_free(file);

    if(!write_ok) {
        storage_common_remove(storage, SIGNALMON_TMP_PATH);
        furi_record_close(RECORD_STORAGE);
        return SignalmonSaveStatusWriteError;
    }

    /* Rotate existing primary save -> backup, then atomically replace primary. */
    if(storage_common_exists(storage, SIGNALMON_SAVE_PATH)) {
        storage_common_remove(storage, SIGNALMON_BAK_PATH);
        storage_common_rename(storage, SIGNALMON_SAVE_PATH, SIGNALMON_BAK_PATH);
    }

    FS_Error err = storage_common_rename(storage, SIGNALMON_TMP_PATH, SIGNALMON_SAVE_PATH);
    furi_record_close(RECORD_STORAGE);

    return (err == FSE_OK) ? SignalmonSaveStatusOk : SignalmonSaveStatusWriteError;
}

bool signalmon_save_delete(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) return false;
    storage_common_remove(storage, SIGNALMON_SAVE_PATH);
    storage_common_remove(storage, SIGNALMON_TMP_PATH);
    storage_common_remove(storage, SIGNALMON_BAK_PATH);
    furi_record_close(RECORD_STORAGE);
    return true;
}

const char* signalmon_save_status_text(SignalmonSaveStatus status) {
    switch(status) {
    case SignalmonSaveStatusOk:
        return "Saved OK";
    case SignalmonSaveStatusNotFound:
        return "New game";
    case SignalmonSaveStatusNoSD:
        return "No SD card";
    case SignalmonSaveStatusFull:
        return "SD card full";
    case SignalmonSaveStatusCorrupt:
        return "Save corrupt";
    case SignalmonSaveStatusRecoveredBackup:
        return "Backup loaded";
    case SignalmonSaveStatusMigratedV1:
        return "Save migrated";
    case SignalmonSaveStatusMigratedV2:
        return "Save upgraded";
    case SignalmonSaveStatusWriteError:
        return "Save error";
    default:
        return "Unknown";
    }
}
