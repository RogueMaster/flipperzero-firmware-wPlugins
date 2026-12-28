/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Reads a CommTech chip with the Flipper's NFC front end. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CP_SLOTS 16216 /* the whole chip, one bit per slot */

typedef struct {
    uint8_t* amp; /* field amplitude in each slot; the chip's reply moves it by a count or two */
    uint32_t count; /* slots read */
    const char* error;
} CpResult;

/* Runs one complete read: field on for warmup_ms, wake, read every slot, field off. Blocks for
 * about 1 s plus the warm-up. Returns false on error (result->error says why). Free the result
 * with cp_result_free either way. */
bool cp_capture_run(uint32_t warmup_ms, CpResult* result);

/* Reads the chip's ID burst, then the start of its main data: amp holds CP_ID_BURST slots followed by
 * CP_ID_MAIN. Otherwise like cp_capture_run. The ID is the only part of the burst that differed
 * between the chips compared. */
#define CP_ID_BURST 188
#define CP_ID_MAIN  512
#define CP_ID_SLOT  117 /* first slot of the ID */
#define CP_ID_BITS  56
bool cp_capture_id(uint32_t warmup_ms, CpResult* result);

void cp_result_free(CpResult* result);
