/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "zf_checks.h"

#define ZF_PC_PENDING ZF_ROOT "/.pc-pending"

// FSE_NOT_EXIST is the only result that permits a new console write.
FS_Error zf_legacy_write_status(Storage*);
typedef struct {
    uint8_t gpio, details, vibrate, remember;
    char directory[NAND_SESSION_PATH];
} ZfPreferences;

typedef struct {
    char rows[3][24]; /* Newest first. Display only, never proof of a backup. */
} ZfHistory;

bool zf_preferences(Storage*, ZfPreferences*, bool save);
bool zf_history(Storage*, const char* folder, ZfHistory*, const char* event);
bool zf_pc_marker(Storage*, char* label, bool create);
