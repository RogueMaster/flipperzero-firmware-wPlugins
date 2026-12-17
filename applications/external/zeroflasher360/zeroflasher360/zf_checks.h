/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "zf_files.h"
#include "../app/nand_session.h"

#if defined(__arm__) && defined(__ELF__)
#define ZF_CHECK_CODE __attribute__((section(".zf_checks"), noinline))
#else
#define ZF_CHECK_CODE
#endif

typedef struct {
    uint32_t started, updated, last, total, elapsed, remaining, kib;
    uint32_t origin;
    bool rate, eta, projected;
} ZfMeter;

typedef struct {
    uint32_t save, read, sd, validate, compare, program;
    unsigned publication, validation;
    bool writing;
} ZfForecast;
ZF_CHECK_CODE void zf_forecast_stage(ZfForecast*, const char*, const ZfMeter*, const char*);
ZF_CHECK_CODE uint32_t zf_forecast_write(ZfForecast*, uint32_t changed, uint32_t units);
ZF_CHECK_CODE void zf_forecast_apply(const ZfForecast*, const char*, ZfMeter*);
ZF_CHECK_CODE bool zf_meter_update(
    ZfMeter* m,
    bool restart,
    uint32_t now,
    uint32_t hz,
    uint32_t done,
    uint32_t total,
    unsigned unit);
ZF_CHECK_CODE uint64_t zf_space_needed(uint32_t pages, unsigned sector, bool pc_write);
typedef struct {
    uint8_t digest[32];
    uint32_t ecc_errors, bad_blocks, first_bad;
    bool raw, layout_known, metadata, receipt, hash_match;
} ZfScan;
enum {
    ZfBad = 1,
    ZfEcc = 2,
    ZfRemap = 4,
    ZfChanged = 8
};
typedef struct {
    uint8_t* flags; /* One byte per physical block or logical data group. Caller frees. */
    unsigned blocks, block_pages, selected, changed, remaps, errors, bad;
    uint16_t candidate;
    uint32_t ecc_pages, unstable, first_unstable;
    uint8_t fingerprint[32], layout;
    bool identified;
    uint32_t different_bytes, spare_bytes, first_page;
    const char* kernel;
    const char *board, *identity;
    bool logical;
} ZfMap;
#include "../app/nand_paths.h"
enum {
    ZfFolderSize = sizeof(ZF_DATA_DIR "/Xbox-000000000000")
};
ZF_CHECK_CODE bool
    zf_known_folder(Storage*, ZfProbeRead, void*, unsigned, char folder[ZfFolderSize]);
ZF_CHECK_CODE const char*
    zf_live_health(ZfProbeRead, void*, uint32_t, uint8_t, ZfMap*, NandBackupProgress, void*);
ZF_CHECK_CODE const char*
    zf_map(Storage*, const ZfFile*, const char* other, ZfMap*, NandBackupProgress, void*);
ZF_CHECK_CODE const char* zf_scan(
    Storage* storage,
    const ZfFile* file,
    ZfScan* result,
    NandBackupProgress progress,
    void* context);
ZF_CHECK_CODE bool zf_folder_path(const char* path);
ZF_CHECK_CODE bool zf_destination(
    Storage* storage,
    const char* stage,
    uint64_t bytes,
    bool emmc,
    FuriString* final);
ZF_CHECK_CODE bool zf_folder_name(Storage* storage, const char* folder, char* name, bool save);
ZF_CHECK_CODE bool
    zf_target_info(const NandProgramIo* io, const NandProgramPlan* plan, ZfProbe* probe);
