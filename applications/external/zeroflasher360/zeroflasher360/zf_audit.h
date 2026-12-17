/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "zf_checks.h"

typedef struct {
    unsigned files, matched, missing, damaged, duplicates;
    bool limited;
} ZfAudit;
typedef bool (*ZfAuditIssue)(void*, const char*, const char*, const char* duplicate_of);

/* Single foreground owner. Reuse the app's closed viewer as scan scratch. */
ZF_CHECK_CODE const char*
    zf_audit(Storage*, ZfFile*, ZfAudit*, NandBackupProgress, ZfAuditIssue, void*);
