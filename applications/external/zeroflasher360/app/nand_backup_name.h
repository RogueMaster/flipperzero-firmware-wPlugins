/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "nand_session.h"
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

/* base is a validated SD path without the extension. Only FSE_NOT_EXIST
 * means free. A detached marker, digest, receipt or write record reserves the name. */
static inline FS_Error
    nand_backup_name_status(Storage* storage, const char* base, const char* own_stage) {
    static const char* const suffixes[] = {
        "nand",
        "emmc",
        "bin",
        "part",
        "bin.part",
        "verified",
        "sha256",
        "nand.verified",
        "emmc.verified",
        "bin.verified",
        "nand.sha256",
        "emmc.sha256",
        "bin.sha256",
        "nand.write-reviewed",
        "nand.write-verified",
        "emmc.write-reviewed",
        "emmc.write-verified",
        "bin.write-reviewed",
        "bin.write-verified"};
    char path[NAND_SESSION_PATH + 24];
    if(!storage || !base || !*base || strlen(base) >= NAND_SESSION_PATH) return FSE_EXIST;
    for(unsigned i = 0; i < sizeof suffixes / sizeof *suffixes; ++i) {
        int n = snprintf(path, sizeof path, "%s.%s", base, suffixes[i]);
        if(n < 0 || (size_t)n >= sizeof path) return FSE_EXIST;
        if(own_stage && !strcmp(suffixes[i], "part") && !strcmp(path, own_stage)) continue;
        FS_Error status = storage_common_stat(storage, path, NULL);
        if(status != FSE_NOT_EXIST) return status;
    }
    return FSE_NOT_EXIST;
}
