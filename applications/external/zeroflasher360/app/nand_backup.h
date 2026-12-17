/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <storage/storage.h>
#include "nand_bus.h"
typedef bool (*NandBackupProgress)(void*, const char*, uint32_t, uint32_t);
/* One physical backup policy for explicit reads and all pre-write backups.
 * Caller owns active bus lifetime. Saves to an exclusive .part, then requires a
 * matching second console read, exact size/close, then a complete reopened final
 * file hash/size/close check. Publication uses an exclusive verified copy, never SDK rename.
 * Failed stages/final copies stay for diagnosis and are never accepted evidence.
 * saved identifies the stage on a failed copy; inspect any final copy too. Exclusive caller ownership of SD paths is required. */
bool nand_backup_create(
    Storage*,
    NandBus*,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress,
    void*);

/* Digest binds the first console pass to the stored bytes independently read
 * during the matching second console pass. Published only after file close and
 * final-path rehash, size and close checks. A cancellation after publication
 * retains evidence for the committed image, while the operation returns false.
 * Callers must finish the receipt and stop before starting any write. */
typedef struct {
    uint32_t bytes;
    uint8_t sha256[32];
} NandBackupEvidence;
bool nand_backup_create_evidence(
    Storage*,
    NandBus*,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress,
    void*,
    NandBackupEvidence*);

/* Choose an exclusive destination after the two console reads agree.
 * The normal verified publication and cancellation checks remain mandatory. */
typedef bool (*NandDestination)(Storage*, const char*, uint64_t, bool, FuriString*);
bool nand_backup_grouped(
    Storage*,
    NandBus*,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress,
    void*,
    NandBackupEvidence*,
    NandDestination);

/* Explicit console reads only. Never used to authorize or resume a write. */
typedef enum {
    NandReadStorage,
    NandReadBus,
    NandReadChanged,
    NandReadMismatch,
    NandReadComplete
} NandReadState;
typedef struct {
    char stage[80];
    uint32_t retained;
    bool resume;
    NandReadState state;
} NandReadJob;
bool nand_backup_grouped_status(
    Storage*,
    NandBus*,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress,
    void*,
    NandBackupEvidence*,
    NandDestination,
    NandReadJob*);
bool nand_read_prepare(Storage*, NandBus*, uint32_t pages, uint32_t sector, NandReadJob*);
bool nand_read_continue(
    Storage*,
    NandBus*,
    uint32_t pages,
    uint32_t sector,
    FuriString* saved,
    NandBackupProgress,
    void*,
    NandBackupEvidence*,
    NandDestination,
    NandReadJob*);

/* Optional read-only probe of the closed, double-checked stage. Return a static
 * family name or NULL to keep the caller's prefix. Stems are 1–13 ASCII
 * letters, digits, underscores or hyphens. A label never authorizes a write. */
typedef const char* (*NandBackupLabel)(Storage*, const char* stage, uint64_t bytes);
bool nand_backup_create_labeled(
    Storage*,
    NandBus*,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress,
    void*,
    NandBackupEvidence*,
    NandBackupLabel);
