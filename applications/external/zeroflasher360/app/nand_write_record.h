/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "nand_session.h"
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#define NAND_WRITE_RECORD_BYTES 640u
#include "nand_paths.h"
#define NAND_WRITE_PENDING ZF_DATA_DIR "/write.pending"
typedef struct {
    uint32_t config, source_bytes, data_offset;
    uint8_t source_sha256[32], backup_sha256[32];
    bool backup_bound;
    char source[NAND_SESSION_PATH], backup[NAND_SESSION_PATH];
} NandWriteRecord;
typedef enum {
    NandWriteMissing,
    NandWritePending,
    NandWriteInvalid,
    NandWriteIoError
} NandWriteState;
bool nand_write_encode(const NandWriteRecord*, uint8_t[NAND_WRITE_RECORD_BYTES]);
bool nand_write_decode(const uint8_t*, size_t, NandWriteRecord*);
NandWriteState nand_write_load(Storage*, NandWriteRecord*);
/* Read-only lookup in pending and archived records. Hash the backup before use. */
bool nand_write_find_backup(Storage*, const char*, NandWriteRecord*);
/* Exclusive, synced, closed and reread before ANY destructive bus callback.
 * Failed stages are retained as uncertainty; never removed automatically. */
bool nand_write_begin(Storage*, const NandWriteRecord*);
/* Exclusive archive copy, sync/close and canonical reopened readback, then
 * recheck pending identity before removing it. No SDK rename. Failed archives
 * are retained. An identical checked archive permits retrying pending cleanup.
 * Foreign or partial archives are never overwritten.
 * Removal errors can leave either pending state or an already verified archive;
 * no atomicity/durability claim. Caller exclusively owns record paths.
 * verified is only for complete
 * target readback AND successful input closes. Review is user acknowledgement,
 * not a recovered/booted console or permission to resume an old sequence. */
bool nand_write_archive(Storage*, const NandWriteRecord*, bool verified);
typedef enum {
    NandWriteBackupOk,
    NandWriteBackupInvalid,
    NandWriteBackupIoError,
    NandWriteBackupChanged,
    NandWriteBackupCancelled,
    NandWriteBackupNoMemory,
    NandWriteBackupLegacy
} NandWriteBackupResult;
NandWriteBackupResult nand_write_check_backup(
    Storage*,
    const NandWriteRecord*,
    bool (*)(void*, uint32_t, uint32_t),
    void*);
void nand_write_review_action(Storage*, DialogsApp*, bool (*)(void*, uint32_t, uint32_t), void*);
