/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_bench.h"
#include "zf_files.h"
#include "../app/nand_optional_alloc.h"
#include <furi.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    Sample = 1u << 20,
    Chunk = 4096
};

void zf_bench_ram(char text[80]) {
    snprintf(
        text,
        80,
        "Free %lu KiB\nLargest block %lu KiB\nLow mark %lu KiB",
        (unsigned long)(memmgr_get_free_heap() / 1024),
        (unsigned long)(memmgr_heap_get_max_free_block() / 1024),
        (unsigned long)(memmgr_get_minimum_free_heap() / 1024));
}

/* Include sync in the write rate and read-back checks in the read rate.
 * The position-dependent data detects missing or repeated chunks. */
static const char* pass(
    File* file,
    bool write,
    bool verify,
    uint32_t* buf,
    size_t chunk,
    uint32_t* rate,
    NandBackupProgress progress,
    void* context) {
    const char* stage = write ? "Test SD write" : "Test SD read";
    uint32_t start = furi_get_tick();
    for(uint32_t offset = 0; offset < Sample; offset += chunk) {
        if(progress && !progress(context, stage, offset / 512, Sample / 512)) return "Cancelled";
        if(!write && (storage_file_read(file, buf, chunk) != chunk ||
                      storage_file_get_error(file) != FSE_OK))
            return "SD read failed";
        if(verify) {
            for(unsigned i = 0; i < chunk / 4; ++i) {
                uint32_t word = 0x5aa50000u ^ (offset / 4 + i);
                if(write)
                    buf[i] = word;
                else if(buf[i] != word)
                    return "SD data mismatch";
            }
        }
        if(write && (storage_file_write(file, buf, chunk) != chunk ||
                     storage_file_get_error(file) != FSE_OK))
            return "SD write failed";
    }
    if(write && (!storage_file_sync(file) || storage_file_get_error(file) != FSE_OK))
        return "SD sync failed";
    uint32_t ticks = furi_get_tick() - start;
    if(!ticks) return "Timer unavailable";
    if(progress && !progress(context, stage, Sample / 512, Sample / 512)) return "Cancelled";
    *rate = (Sample / 1024) * furi_ms_to_ticks(1000) / ticks;
    return NULL;
}

const char* zf_bench_sd(
    Storage* storage,
    const char* source,
    ZfBench* result,
    NandBackupProgress progress,
    void* context) {
    *result = (ZfBench){0};
    char scratch[sizeof(ZF_ROOT "/test-00000000.tmp")];
    if(!source) {
        uint64_t total, available;
        if(storage_common_fs_info(storage, "/ext", &total, &available) != FSE_OK)
            return "Cannot read SD space";
        if(available < Sample * 2) return "Need 2 MiB free";
        snprintf(
            scratch, sizeof(scratch), ZF_ROOT "/test-%08lX.tmp", (unsigned long)furi_get_tick());
    }

    File* file = storage_file_alloc(storage);
    if(!file) return "Low RAM";
    uint32_t fallback[256];
    uint32_t* buf = nand_optional_alloc(Chunk, malloc);
    if(!buf) buf = fallback;
    size_t chunk = buf == fallback ? sizeof(fallback) : Chunk;
    bool opened = source ? storage_file_open(file, source, FSAM_READ, FSOM_OPEN_EXISTING) :
                           storage_file_open(file, scratch, FSAM_READ_WRITE, FSOM_CREATE_NEW);
    const char* error = NULL;
    ZfBench rates = {.chunk_bytes = chunk};
    if(!opened || storage_file_get_error(file) != FSE_OK)
        error = source ? "Cannot open image" : "Cannot create test file";
    else if(!source) {
        error = pass(file, true, true, buf, chunk, &rates.write_kib, progress, context);
        if(!error && (!storage_file_seek(file, 0, true) || storage_file_get_error(file) != FSE_OK))
            error = "SD seek failed";
    }
    if(!error) error = pass(file, false, !source, buf, chunk, &rates.read_kib, progress, context);
    if((!storage_file_close(file) || storage_file_get_error(file) != FSE_OK) && !error)
        error = "SD close failed";
    storage_file_free(file);
    if(buf != fallback) free(buf);
    if(!source && opened && storage_common_remove(storage, scratch) != FSE_OK)
        return "Test file remains\nin app data";
    if(!error) *result = rates;
    return error;
}
