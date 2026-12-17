/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "nand_image.h"
typedef enum {
    NandProgramSource,
    NandProgramBackup,
    NandProgramTarget
} NandProgramInput;
typedef enum {
    NandProgramValidate,
    NandProgramBackupCheck,
    NandProgramWrite,
    NandProgramVerify,
    NandProgramBackupVerify,
    NandProgramCompare
} NandProgramStage;
typedef enum {
    NandProgramOk,
    NandProgramInvalid,
    NandProgramIoError,
    NandProgramBadEcc,
    NandProgramBadMarker,
    NandProgramCancelled,
    NandProgramMismatch,
    NandProgramSourceChanged,
    NandProgramBackupChanged,
    NandProgramDigestMismatch
} NandProgramResult;
typedef struct {
    uint32_t total_pages, first_page, pages, block_pages, sector;
    uint8_t layout;
    bool emmc;
} NandProgramPlan;
typedef struct {
    void* context;
    bool (*read)(void*, NandProgramInput, uint32_t byte_offset, void*, size_t);
    bool (*erase)(void*, uint32_t first_page);
    bool (*write)(void*, uint32_t page, const uint8_t raw[528]);
    bool (*progress)(void*, NandProgramStage, uint32_t done, uint32_t total);
} NandProgramIo;
/* Offset is in logical DATA bytes; source size includes spare for NAND. NAND
 * ranges must cover whole erase blocks; eMMC ranges cover whole sectors within
 * the first 48 MiB. Unknown configs/bounds/unaligned inputs leave plan unchanged. */
bool nand_program_plan(
    uint32_t config,
    uint64_t source_bytes,
    uint32_t data_offset,
    NandProgramPlan*);
/* Caller obtains a separate double-read-verified full physical backup and final
 * confirmation before calling. Both files stay immutable. Checks source ECC /
 * affected markers and rechecks ALL target bytes against backup before erasing.
 * Writes only selected whole blocks; verifies all target bytes against the
 * source overlay plus untouched backup, and hashes the live source range
 * against the approved source digest. Cancellation occurs between blocks.
 * Fixed memory, no correction/remapping. Writes are not atomic: I/O/power failure
 * after erase can leave a block incomplete. Source changes are detected, not undone. */
NandProgramResult nand_program_range(
    const NandProgramIo*,
    uint32_t config,
    uint64_t source_bytes,
    uint32_t data_offset);
const char* nand_program_error(NandProgramResult);

/* Read-only preflight used before spending a full console backup pass. Digest
 * is published only after complete validation; no target callbacks are used. */
NandProgramResult nand_program_check_source(
    const NandProgramIo*,
    uint32_t config,
    uint64_t source_bytes,
    uint32_t data_offset,
    uint8_t sha256[32]);

/* Same engine, additionally requires the source to match the complete read-only
 * preflight digest taken before backup/confirmation. Rejects changed source
 * before the first target erase/write; digest must remain valid for the call. */
NandProgramResult nand_program_range_checked(
    const NandProgramIo*,
    uint32_t config,
    uint64_t source_bytes,
    uint32_t data_offset,
    const uint8_t expected_source[32]);

/* Informational only. Execution independently rechecks both files and target. */
NandProgramResult nand_program_preview(
    const NandProgramIo*,
    uint32_t config,
    uint64_t source_bytes,
    uint32_t data_offset,
    uint32_t* changed);

/* Requires exact source AND full physical-backup digests. Checks backup during
 * full target preflight before mutation, then hashes every backup byte again
 * after target/source verification. No success with a changed recovery file. */
NandProgramResult nand_program_range_bound(
    const NandProgramIo*,
    uint32_t config,
    uint64_t source_bytes,
    uint32_t data_offset,
    const uint8_t source_sha256[32],
    const uint8_t backup_sha256[32]);
