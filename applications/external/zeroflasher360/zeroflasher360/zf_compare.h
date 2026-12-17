/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "../app/nand_backup.h"
typedef enum {
    ZfCompareMatch,
    ZfCompareSize,
    ZfCompareSd,
    ZfCompareBus,
    ZfCompareMismatch,
    ZfCompareCancelled,
} ZfCompareResult;

/* Compare an open image at offset zero against every physical console page.
 * The caller retains file and bus ownership, including close/error handling.
 * Optional page reports the first mismatch or console read error (zero based).
 * For a failed SD batch, it identifies the first requested page in the batch.
 * UINT32_MAX means no page applies. */
ZfCompareResult zf_compare_detail(
    File* file,
    NandBus* bus,
    uint32_t pages,
    NandBackupProgress progress,
    void* context,
    uint32_t* page);
bool zf_compare_pages(
    File* file,
    NandBus* bus,
    uint32_t pages,
    NandBackupProgress progress,
    void* context);
