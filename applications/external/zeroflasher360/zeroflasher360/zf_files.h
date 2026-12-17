/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "zf_probe.h"
#include "../app/nand_backup.h"
#include "../app/nand_publish.h"
#include "../app/nand_program.h"

#include "../app/nand_paths.h"
#define ZF_ROOT ZF_DATA_DIR
ZF_IMAGE_CODE bool zf_image_candidate(const char* name, uint64_t bytes);
enum {
    ZfVisibleRows = 4,
    ZfStemMax = 24
};

typedef struct {
    uint32_t config;
    NandBackupEvidence evidence;
} ZfReceipt;

typedef enum {
    ZfInspect,
    ZfCompare,
    ZfRestore,
    ZfImport
} ZfFileAction;
typedef struct {
    const char* path; /* Borrowed from the picker until the view closes. */
    ZfProbe probe;
    ZfReceipt receipt;
    ZfFileAction action;
    bool invalid_receipt;
    bool verification_failed;
    unsigned first, count;
    char lines[32][24];
} ZfFile;

ZF_IMAGE_CODE bool zf_receipt_matches(Storage* s, const ZfFile* f, const uint8_t digest[32]);
ZF_IMAGE_CODE bool zf_save_receipt(Storage* storage, const char* path, const ZfReceipt* receipt);
const char* zf_backup_label(Storage* storage, const char* stage, uint64_t bytes);
bool zf_valid_stem(const char* stem);
bool zf_can_rename(const ZfFile* file);
/* Exclusive ownership of the SD paths is required. On success the caller must
 * discard the old selection. Never infers a receipt from the image itself. */
ZF_IMAGE_CODE const char* zf_rename_backup(
    Storage* storage,
    const ZfFile* file,
    const char* stem,
    NandPublishProgress progress,
    void* ctx);
/* Read-only. No GPIO or open handle retained. Returns NULL on success. */
ZF_IMAGE_CODE const char* zf_file_open(Storage* storage, const char* path, ZfFile* file);
/* Read-only J-Runner geometry. Zero means this image cannot emulate a full
 * flash. Never use an inferred config to approve a restore or create a receipt. */
ZF_IMAGE_CODE uint32_t zf_file_usb_config(const ZfFile* file);
/* NULL when a write action is available, still subject to live preflight. */
ZF_IMAGE_CODE const char* zf_file_block_reason(const ZfFile* file);
void zf_scroll(ZfFile* file, int delta);
ZF_IMAGE_CODE const char* zf_file_check(
    Storage* storage,
    const ZfFile* file,
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    const uint8_t digest[32]);
