// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once
#include "../nfc/payload.h"

#define BACKUP_FOLDER    "lenix_nfc_writer"
#define BACKUP_DIRECTORY "/ext/apps_data/" BACKUP_FOLDER
enum {
    BackupPathSize = sizeof(BACKUP_DIRECTORY "/00000000-00.bin")
};

typedef enum {
    BackupOk,
    BackupMissing,
    BackupInvalid,
    BackupNoCard,
    BackupOpenError,
    BackupNameExhausted,
    BackupWriteError,
    BackupVerifyError,
} BackupResult;

// path is empty unless this call created the named file.
BackupResult backup_data(const TagReading* tag, char path[BackupPathSize]);

// Start in the current folder when available, otherwise prefer existing legacy files.
const char* backup_browser_start(void);

// Only the 32 data bytes are stored. No UID or lock information is inferred.
bool load_backup(const char* path, Payload* output);
