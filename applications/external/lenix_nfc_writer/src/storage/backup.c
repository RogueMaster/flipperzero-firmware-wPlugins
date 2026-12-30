// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "backup.h"
#include <furi.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

static bool read_bytes(File* file, const char* path, uint8_t bytes[PayloadSize]) {
    bool opened = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool valid = opened && storage_file_size(file) == PayloadSize &&
                 storage_file_read(file, bytes, PayloadSize) == PayloadSize;
    return storage_file_close(file) && valid;
}

const char* backup_browser_start(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const char* start = BACKUP_DIRECTORY;
    if(!storage_dir_exists(storage, start)) {
        start = storage_dir_exists(storage, "/ext/nfc/lenix") ? "/ext/nfc/lenix" : "/ext";
    }
    furi_record_close(RECORD_STORAGE);
    return start;
}

bool load_backup(const char* path, Payload* output) {
    *output = (Payload){0};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    Payload candidate = {0};
    bool valid = read_bytes(file, path, candidate.bytes);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(valid) *output = candidate;
    return valid;
}

static BackupResult save_new(File* file, const uint8_t* bytes, char* path) {
    unsigned tick = (unsigned)furi_get_tick();
    for(unsigned index = 0; index < 100; ++index) {
        // Each candidate is opened exclusively, even after a tick wrap or reboot.
        snprintf(path, BackupPathSize, BACKUP_DIRECTORY "/%08X-%02u.bin", tick, index);
        if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW)) {
            FS_Error error = storage_file_get_error(file);
            storage_file_close(file);
            path[0] = 0;
            if(error == FSE_EXIST) continue;
            return BackupOpenError;
        }

        bool written = storage_file_write(file, bytes, PayloadSize) == PayloadSize &&
                       storage_file_sync(file);
        if(!storage_file_close(file) || !written) return BackupWriteError;
        uint8_t actual[PayloadSize];
        if(!read_bytes(file, path, actual) || memcmp(actual, bytes, PayloadSize)) {
            return BackupVerifyError;
        }
        return BackupOk;
    }
    return BackupNameExhausted;
}

BackupResult backup_data(const TagReading* tag, char path[BackupPathSize]) {
    path[0] = 0;
    if(!tag) return BackupMissing;
    if(!valid_reading(tag)) return BackupInvalid;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    BackupResult result = BackupNoCard;
    if(storage_sd_status(storage) == FSE_OK) {
        result = BackupOpenError;
        if(storage_simply_mkdir(storage, "/ext/apps_data") &&
           storage_simply_mkdir(storage, BACKUP_DIRECTORY)) {
            File* file = storage_file_alloc(storage);
            result = save_new(file, tag->payload.bytes, path);
            storage_file_free(file);
        }
    }
    furi_record_close(RECORD_STORAGE);
    return result;
}
