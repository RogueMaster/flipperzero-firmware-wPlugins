/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_audit.h"
#include "../app/nand_optional_alloc.h"
#include "../app/nand_publish.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct Seen {
    uint8_t hash[32];
    char label[23];
    struct Seen* next;
} Seen;
typedef struct {
    Storage* storage;
    ZfFile* file;
    ZfAudit* totals;
    NandBackupProgress progress;
    ZfAuditIssue issue;
    void* ctx;
    Seen* seen;
    bool cancelled;
} Audit;

static bool advance(void* context, uint32_t done, uint32_t total) {
    Audit* a = context;
    if(a->progress && !a->progress(a->ctx, "Audit SD backup", done, total)) a->cancelled = true;
    return !a->cancelled;
}

/* Add the end of the console ID to distinguish identically named originals. */
static void label(const char* path, char out[23]) {
    const char* slash = strrchr(path, '/');
    if(slash > path + sizeof(ZF_ROOT))
        snprintf(out, 23, "%.4s/%.17s", slash - 4, slash + 1);
    else
        snprintf(out, 23, "%.22s", slash + 1);
}

static const char* remember(Audit* a, const uint8_t hash[32], const char* name) {
    for(Seen* p = a->seen; p; p = p->next)
        if(!memcmp(p->hash, hash, 32)) return p->label;
    Seen* entry = nand_optional_alloc(sizeof(Seen), malloc);
    if(!entry)
        a->totals->limited = true;
    else {
        strcpy(entry->label, name);
        memcpy(entry->hash, hash, 32);
        entry->next = a->seen;
        a->seen = entry;
    }
    return NULL;
}

static bool check(Audit* a, const char* path) {
    ZfAudit* r = a->totals;
    uint8_t hash[32];
    uint32_t size;
    ++r->files;
    const char* reason = NULL;
    char name[23];
    label(path, name);
    const char* same = NULL;
    if(!advance(a, 0, 0)) return false;
    if(zf_file_open(a->storage, path, a->file) ||
       !nand_publish_hash(a->storage, path, hash, &size, advance, a) ||
       size != a->file->probe.image.file_bytes) {
        if(a->cancelled) return false;
        ++r->damaged;
        reason = "Size or read error";
    } else {
        same = remember(a, hash, name);
        if(same) ++r->duplicates;
        if(a->file->invalid_receipt) {
            ++r->damaged;
            reason = "Invalid receipt";
        } else if(a->file->action != ZfRestore) {
            ++r->missing;
            reason = "No receipt";
        } else if(!zf_receipt_matches(a->storage, a->file, hash)) {
            ++r->damaged;
            reason = "Hash mismatch";
        } else {
            ++r->matched;
            if(same) reason = "Duplicate";
        }
    }
    return !reason || !a->issue || a->issue(a->ctx, name, reason, same);
}

/* The backup writer uses exactly two levels. Never walk unrelated SD trees.
 * Include truncated files even when the image picker would filter them out. */
ZF_CHECK_CODE static const char* walk(Audit* a, const char* folder, bool root) {
    File* d = storage_file_alloc(a->storage);
    const char* error = "Cannot read folder.";
    if(d && storage_dir_open(d, folder)) {
        char name[NAND_SESSION_PATH], path[NAND_SESSION_PATH];
        FileInfo info;
        error = NULL;
        while(storage_dir_read(d, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            bool dir = (info.flags & FSF_DIRECTORY) != 0;
            const char* ext = strrchr(name, '.');
            if(dir) {
                if(!root || strncmp(name, "Xbox-", 5)) continue;
            } else {
                if(!ext || (strcasecmp(ext, ".nand") && strcasecmp(ext, ".emmc") &&
                            strcasecmp(ext, ".bin")))
                    continue;
                if(info.size == 544 && !strncmp(name, "mini_emmc_card_", 15)) continue;
            }
            int n = snprintf(path, sizeof(path), "%s/%s", folder, name);
            if(n < 0 || n >= (int)sizeof(path) || !nand_session_source_valid(path)) {
                error = "Unsupported SD path.";
                break;
            }
            if(dir) {
                if(zf_folder_path(path)) error = walk(a, path, false);
            } else if(!check(a, path))
                error = "Audit cancelled.";
            if(error) break;
        }
        FS_Error status = storage_file_get_error(d);
        if(!storage_dir_close(d) || (status != FSE_OK && status != FSE_NOT_EXIST))
            error = "Folder read failed.";
    }
    if(d) storage_file_free(d);
    return error;
}

const char* zf_audit(
    Storage* storage,
    ZfFile* file,
    ZfAudit* totals,
    NandBackupProgress progress,
    ZfAuditIssue issue,
    void* context) {
    *totals = (ZfAudit){0};
    Audit a = {storage, file, totals, progress, issue, context, NULL, false};
    const char* error = walk(&a, ZF_ROOT, true);
    while(a.seen) {
        Seen* entry = a.seen;
        a.seen = entry->next;
        free(entry);
    }
    file->path = NULL;
    return error;
}
