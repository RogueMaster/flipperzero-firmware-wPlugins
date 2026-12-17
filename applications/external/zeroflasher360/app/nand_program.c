/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_program.h"
#include "nand_sha256.h"
#include <string.h>
bool nand_program_plan(uint32_t config, uint64_t bytes, uint32_t off, NandProgramPlan* plan) {
    if(!plan || !bytes || off % 512) return false;
    NandProgramPlan p = {0};
    if(config == 0xc0462002u) {
        p.emmc = true;
        p.total_pages = 98304;
        p.block_pages = 1;
        p.sector = 512;
        p.layout = 3;
    } else {
        NandGeometry geometry;
        if(!nand_geometry_from_config(config, &geometry)) return false;
        p.total_pages = geometry.pages;
        p.block_pages = geometry.pages_per_block;
        p.sector = 528;
        p.layout = geometry.spare_layout;
    }
    if(bytes % p.sector || bytes / p.sector > p.total_pages) return false;
    p.pages = (uint32_t)(bytes / p.sector);
    p.first_page = off / 512;
    if(p.first_page > p.total_pages || p.pages > p.total_pages - p.first_page ||
       p.first_page % p.block_pages || p.pages % p.block_pages)
        return false;
    *plan = p;
    return true;
}
static bool poll(const NandProgramIo* io, NandProgramStage stage, uint32_t done, uint32_t total) {
    return !io->progress || io->progress(io->context, stage, done, total);
}
static NandProgramResult
    source_hash(const NandProgramIo* io, const NandProgramPlan* p, uint8_t digest[32]) {
    NandSha256 hash;
    nand_sha256_init(&hash);
    uint8_t raw[528];
    for(uint32_t page = 0; page < p->pages; ++page) {
        if(!(page % p->block_pages) && !poll(io, NandProgramValidate, page, p->pages))
            return NandProgramCancelled;
        if(!io->read(io->context, NandProgramSource, page * p->sector, raw, p->sector))
            return NandProgramIoError;
        if(!p->emmc) {
            if(!nand_ecc_valid(raw)) return NandProgramBadEcc;
            if((p->layout != 2 || page % p->block_pages < 2) &&
               nand_page_bad_marker(raw, p->layout))
                return NandProgramBadMarker;
        }
        nand_sha256_update(&hash, raw, p->sector);
    }
    nand_sha256_final(&hash, digest);
    return NandProgramOk;
}
NandProgramResult nand_program_check_source(
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    uint32_t off,
    uint8_t sha256[32]) {
    NandProgramPlan plan;
    uint8_t digest[32];
    if(!io || !io->read || !sha256 || !nand_program_plan(config, bytes, off, &plan))
        return NandProgramInvalid;
    NandProgramResult result = source_hash(io, &plan, digest);
    if(result == NandProgramOk) memcpy(sha256, digest, 32);
    return result;
}
/* Compare all physical bytes, including spare. Stop at the first difference.
 * A changed NAND block must be restored in full after erase. */
static bool block_delta(
    const NandProgramIo* io,
    const NandProgramPlan* p,
    uint32_t first,
    uint8_t* source,
    uint8_t* backup,
    bool* changed) {
    for(uint32_t page = first; page < first + p->block_pages; ++page) {
        if(!io->read(io->context, NandProgramSource, page * p->sector, source, p->sector) ||
           !io->read(
               io->context,
               NandProgramBackup,
               (p->first_page + page) * p->sector,
               backup,
               p->sector))
            return false;
        if(memcmp(source, backup, p->sector)) {
            *changed = true;
            return true;
        }
    }
    *changed = false;
    return true;
}

NandProgramResult nand_program_preview(
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    uint32_t off,
    uint32_t* changed) {
    NandProgramPlan p;
    if(!changed || !io || !io->read || !nand_program_plan(config, bytes, off, &p))
        return NandProgramInvalid;
    uint8_t source[528], backup[528];
    uint32_t count = 0;
    for(uint32_t i = 0; i < p.pages; i += p.block_pages) {
        if(!(i % 32) && !poll(io, NandProgramCompare, i, p.pages)) return NandProgramCancelled;
        bool different;
        if(!block_delta(io, &p, i, source, backup, &different)) return NandProgramIoError;
        count += different;
    }
    *changed = count;
    return NandProgramOk;
}

static NandProgramResult run_range(
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    uint32_t off,
    const uint8_t expected_source[32],
    const uint8_t expected_backup[32]) {
    NandProgramPlan p;
    if(!io || !io->read || !io->write || !io->erase || !nand_program_plan(config, bytes, off, &p))
        return NandProgramInvalid;
    uint8_t original[32], digest[32], expected[528], actual[528];
    NandProgramResult result = source_hash(io, &p, original);
    if(result != NandProgramOk) return result;
    if(expected_source && memcmp(original, expected_source, 32)) return NandProgramSourceChanged;
    NandSha256 backup_hash;
    if(expected_backup) nand_sha256_init(&backup_hash);
    /* No target mutation until every backup byte still matches the console. */
    for(uint32_t page = 0; page < p.total_pages; ++page) {
        if(!(page % 32) && !poll(io, NandProgramBackupCheck, page, p.total_pages))
            return NandProgramCancelled;
        if(!io->read(io->context, NandProgramBackup, page * p.sector, expected, p.sector) ||
           !io->read(io->context, NandProgramTarget, page * p.sector, actual, p.sector))
            return NandProgramIoError;
        if(memcmp(expected, actual, p.sector)) return NandProgramMismatch;
        if(expected_backup) nand_sha256_update(&backup_hash, expected, p.sector);
        bool affected = page >= p.first_page && page - p.first_page < p.pages;
        if(affected && !p.emmc && (p.layout != 2 || page % p.block_pages < 2) &&
           nand_page_bad_marker(expected, p.layout))
            return NandProgramBadMarker;
    }
    if(expected_backup) {
        nand_sha256_final(&backup_hash, digest);
        if(memcmp(digest, expected_backup, 32)) return NandProgramBackupChanged;
    }
    result = source_hash(io, &p, digest);
    if(result != NandProgramOk) return result;
    if(memcmp(original, digest, 32)) return NandProgramSourceChanged;
    /* Full, equal digests are already bound to both inputs and the live
     * target. Still run the independent readback and final input hashes. */
    bool identical = expected_backup && p.pages == p.total_pages &&
                     !memcmp(original, expected_backup, 32);
    for(uint32_t page = 0; !identical && page < p.pages; ++page) {
        if(!(page % p.block_pages)) {
            if(!poll(io, NandProgramWrite, page, p.pages)) return NandProgramCancelled;
            if(expected_backup) {
                bool changed;
                if(!block_delta(io, &p, page, expected, actual, &changed))
                    return NandProgramIoError;
                if(!changed) {
                    page += p.block_pages - 1;
                    continue;
                }
            }
            /* Read the first page before erasing, so that failure does not erase
             * this block. Later page read/write failures can still interrupt it. */
            if((!expected_backup || !p.emmc) &&
               !io->read(io->context, NandProgramSource, page * p.sector, expected, p.sector))
                return NandProgramIoError;
            if(!p.emmc && !io->erase(io->context, p.first_page + page)) return NandProgramIoError;
        } else if(!io->read(io->context, NandProgramSource, page * p.sector, expected, p.sector))
            return NandProgramIoError;
        if(!io->write(io->context, p.first_page + page, expected) ||
           !io->read(
               io->context, NandProgramTarget, (p.first_page + page) * p.sector, actual, p.sector))
            return NandProgramIoError;
        if(memcmp(expected, actual, p.sector)) return NandProgramMismatch;
    }
    /* Bind the independent readback to the approved source, even if a
     * transient SD error supplies the same wrong bytes as the target.
     * Reuse the previous SHA state. No extra target or SD pass. */
    nand_sha256_init(&backup_hash);
    for(uint32_t page = 0; page < p.total_pages; ++page) {
        if(!(page % 32) && !poll(io, NandProgramVerify, page, p.total_pages))
            return NandProgramCancelled;
        bool affected = page >= p.first_page && page - p.first_page < p.pages;
        if(!io->read(
               io->context,
               affected ? NandProgramSource : NandProgramBackup,
               (affected ? page - p.first_page : page) * p.sector,
               expected,
               p.sector) ||
           !io->read(io->context, NandProgramTarget, page * p.sector, actual, p.sector))
            return NandProgramIoError;
        if(memcmp(expected, actual, p.sector)) return NandProgramMismatch;
        if(affected) nand_sha256_update(&backup_hash, actual, p.sector);
    }
    nand_sha256_final(&backup_hash, digest);
    if(memcmp(digest, original, 32)) return NandProgramDigestMismatch;
    if(!poll(io, NandProgramVerify, p.total_pages, p.total_pages)) return NandProgramCancelled;
    result = source_hash(io, &p, digest);
    if(result != NandProgramOk) return result;
    if(memcmp(original, digest, 32)) return NandProgramSourceChanged;
    if(expected_backup) {
        nand_sha256_init(&backup_hash);
        for(uint32_t page = 0; page < p.total_pages; ++page) {
            if(!(page % 32) && !poll(io, NandProgramBackupVerify, page, p.total_pages))
                return NandProgramCancelled;
            if(!io->read(io->context, NandProgramBackup, page * p.sector, expected, p.sector))
                return NandProgramIoError;
            nand_sha256_update(&backup_hash, expected, p.sector);
        }
        nand_sha256_final(&backup_hash, digest);
        if(memcmp(digest, expected_backup, 32)) return NandProgramBackupChanged;
    }
    return poll(
               io,
               expected_backup ? NandProgramBackupVerify : NandProgramValidate,
               expected_backup ? p.total_pages : p.pages,
               expected_backup ? p.total_pages : p.pages) ?
               NandProgramOk :
               NandProgramCancelled;
}
NandProgramResult
    nand_program_range(const NandProgramIo* io, uint32_t config, uint64_t bytes, uint32_t off) {
    return run_range(io, config, bytes, off, NULL, NULL);
}
NandProgramResult nand_program_range_checked(
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    uint32_t off,
    const uint8_t expected_source[32]) {
    if(!expected_source) return NandProgramInvalid;
    return run_range(io, config, bytes, off, expected_source, NULL);
}
NandProgramResult nand_program_range_bound(
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    uint32_t off,
    const uint8_t source[32],
    const uint8_t backup[32]) {
    if(!source || !backup) return NandProgramInvalid;
    return run_range(io, config, bytes, off, source, backup);
}
const char* nand_program_error(NandProgramResult result) {
    static const char* messages[] = {
        "Range and untouched bytes verified",
        "Invalid geometry/range/alignment",
        "Read/erase/write failure",
        "Source ECC mismatch",
        "Bad-block marker; remap required",
        "Cancelled",
        "Console mismatch",
        "Source changed",
        "Recovery backup changed",
        "Readback hash differs."};
    return (unsigned)result < sizeof messages / sizeof messages[0] ? messages[result] :
                                                                     "Unknown programming error";
}
