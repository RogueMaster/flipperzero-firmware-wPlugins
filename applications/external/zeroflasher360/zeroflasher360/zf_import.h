/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "zf_probe.h"
#include "../app/nand_program.h"

/* Screening only. Passing the screen never authorizes a write. */
bool zf_import_candidate(const ZfProbe* p);

const char* zf_console_match(const NandProgramIo* io, const NandProgramPlan* plan);

/* Read-only mismatch guard for a full imported image after source preflight.
 * NULL means no mismatch found. The caller must still bind the source digest,
 * back up the target and verify the entire operation. */
const char*
    zf_import_check(const ZfProbe* p, const NandProgramIo* io, uint32_t config, uint64_t bytes);
