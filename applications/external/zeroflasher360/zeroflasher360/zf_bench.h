/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "../app/nand_backup.h"

typedef struct {
    uint32_t read_kib, write_kib, chunk_bytes;
} ZfBench;

/* A supplied image is only opened for reading. NULL tests an exclusive
 * temporary file instead. Progress counts 512-byte units per pass. */
const char* zf_bench_sd(
    Storage* storage,
    const char* source,
    ZfBench* result,
    NandBackupProgress progress,
    void* context);
void zf_bench_ram(char text[80]);
