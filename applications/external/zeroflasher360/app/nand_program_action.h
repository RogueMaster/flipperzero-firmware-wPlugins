/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "nand_program.h"
#include <storage/storage.h>
#include <dialogs/dialogs.h>
typedef bool (*NandProgramActionProgress)(void*, const char*, uint32_t, uint32_t);
/* Check the selected file against the completed preflight before taking the
 * recovery backup. Return an error message on refusal, NULL to continue. */
typedef const char* (*NandSourceGuard)(
    void*,
    const NandProgramIo*,
    uint32_t config,
    uint64_t bytes,
    const uint8_t digest[32]);
/* Main hardware app only. Callback must hide progress on done==total before
 * modal dialogs. Source stays read-only; full verified backup and final
 * confirmation remain mandatory. True only after full readback, input
 * checks, close and (if written) successful archival. */
/* Optional read-only preview. Rejection stops before final confirmation.
 * Acceptance never skips the normal Write/Verify prompt or live checks. */
typedef bool (*NandPreviewReview)(void*, const NandProgramPlan*, uint32_t changed);
bool nand_program_action_previewed(
    Storage*,
    DialogsApp*,
    const char*,
    uint32_t,
    bool,
    NandProgramActionProgress,
    void*,
    NandSourceGuard,
    bool (*)(void*),
    NandPreviewReview);
bool nand_program_action_verified(
    Storage*,
    DialogsApp*,
    const char* source,
    uint32_t data_offset,
    bool full_image,
    NandProgramActionProgress,
    void*,
    NandSourceGuard,
    bool (*prepare_link)(void*));
void nand_program_action(
    Storage*,
    DialogsApp*,
    const char* source,
    uint32_t data_offset,
    bool full_image,
    NandProgramActionProgress,
    void*,
    NandSourceGuard,
    bool (*prepare_link)(void*));
