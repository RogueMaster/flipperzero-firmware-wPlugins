/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_write_record.h"
#include "nand_program.h"
#include "nand_publish.h"
#include "nand_sha256.h"
#include "nand_notice.h"
#include <stdio.h>
#include <string.h>
/* Recovery records can outlive the firmware that wrote them. Keep the on-disk
 * integers little-endian and independent of the compiler's struct padding. */
static void put(uint8_t* p, uint32_t n) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(n >> (8 * i));
}
static uint32_t get(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
bool nand_write_encode(const NandWriteRecord* r, uint8_t data[NAND_WRITE_RECORD_BYTES]) {
    if(!data) return false;
    memset(data, 0, NAND_WRITE_RECORD_BYTES);
    NandProgramPlan plan;
    if(!r || !memchr(r->source, 0, sizeof r->source) || !memchr(r->backup, 0, sizeof r->backup) ||
       !nand_session_source_valid(r->source) || !nand_session_source_valid(r->backup) ||
       !strcmp(r->source, r->backup) || strlen(r->backup) > 240 ||
       !nand_program_plan(r->config, r->source_bytes, r->data_offset, &plan))
        return false;
    memcpy(data, r->backup_bound ? "ZFWRITE2" : "ZFWRITE1", 8);
    put(data + 8, r->config);
    put(data + 12, r->source_bytes);
    put(data + 16, r->data_offset);
    put(data + 20, plan.total_pages * plan.sector);
    memcpy(data + 24, r->source_sha256, 32);
    memcpy(data + 64, r->source, strlen(r->source));
    memcpy(data + 320, r->backup, strlen(r->backup));
    if(r->backup_bound) memcpy(data + 576, r->backup_sha256, 32);
    NandSha256 sha;
    nand_sha256_init(&sha);
    nand_sha256_update(&sha, data, 608);
    nand_sha256_final(&sha, data + 608);
    return true;
}
bool nand_write_decode(const uint8_t* data, size_t n, NandWriteRecord* r) {
    if(!r) return false;
    memset(r, 0, sizeof *r);
    if(!data || n != NAND_WRITE_RECORD_BYTES ||
       (memcmp(data, "ZFWRITE1", 8) && memcmp(data, "ZFWRITE2", 8)))
        return false;
    NandSha256 sha;
    uint8_t digest[32];
    nand_sha256_init(&sha);
    nand_sha256_update(&sha, data, 608);
    nand_sha256_final(&sha, digest);
    if(memcmp(digest, data + 608, 32)) return false;
    for(unsigned i = 56; i < 64; ++i)
        if(data[i]) return false;
    bool bound = data[7] == '2';
    if(!bound)
        for(unsigned i = 576; i < 608; ++i)
            if(data[i]) return false;
    for(unsigned base = 64; base <= 320; base += 256) {
        const uint8_t* end = memchr(data + base, 0, 256);
        if(!end) return false;
        for(const uint8_t* p = end; p < data + base + 256; ++p)
            if(*p) return false;
        if(!nand_session_source_valid((const char*)data + base)) return false;
    }
    if(strlen((const char*)data + 320) > 240) return false;
    NandProgramPlan plan;
    if(!strcmp((const char*)data + 64, (const char*)data + 320) ||
       !nand_program_plan(get(data + 8), get(data + 12), get(data + 16), &plan) ||
       get(data + 20) != plan.total_pages * plan.sector)
        return false;
    r->config = get(data + 8);
    r->source_bytes = get(data + 12);
    r->data_offset = get(data + 16);
    r->backup_bound = bound;
    memcpy(r->backup_sha256, data + 576, 32);
    memcpy(r->source_sha256, data + 24, 32);
    memcpy(r->source, data + 64, 256);
    memcpy(r->backup, data + 320, 256);
    return true;
}
static NandWriteState read_record(Storage* s, const char* path, NandWriteRecord* r) {
    if(!r) return NandWriteInvalid;
    memset(r, 0, sizeof *r);
    if(!s) return NandWriteIoError;
    FS_Error status = storage_common_stat(s, path, NULL);
    if(status == FSE_NOT_EXIST) return NandWriteMissing;
    if(status != FSE_OK) return NandWriteIoError;
    File* f = storage_file_alloc(s);
    if(!f) return NandWriteIoError;
    uint8_t data[NAND_WRITE_RECORD_BYTES];
    bool opened = storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool read = opened && storage_file_get_error(f) == FSE_OK &&
                storage_file_size(f) == sizeof data && storage_file_get_error(f) == FSE_OK &&
                storage_file_read(f, data, sizeof data) == sizeof data &&
                storage_file_get_error(f) == FSE_OK && storage_file_size(f) == sizeof data &&
                storage_file_get_error(f) == FSE_OK;
    bool closed = storage_file_close(f) && storage_file_get_error(f) == FSE_OK;
    storage_file_free(f);
    if(!opened || !closed) return NandWriteIoError;
    return read && nand_write_decode(data, sizeof data, r) ? NandWritePending : NandWriteInvalid;
}
NandWriteState nand_write_load(Storage* s, NandWriteRecord* r) {
    return read_record(s, NAND_WRITE_PENDING, r);
}
bool nand_write_find_backup(Storage* s, const char* image, NandWriteRecord* r) {
    if(!s || !image || !r || !nand_session_source_valid(image)) return false;
    if(nand_write_load(s, r) == NandWritePending && r->backup_bound && !strcmp(image, r->backup))
        return true;
    const char* suffixes[] = {"verified", "reviewed"};
    char path[NAND_SESSION_PATH + 24];
    for(unsigned i = 0; i < 2; ++i) {
        int n = snprintf(path, sizeof path, "%s.write-%s", image, suffixes[i]);
        if(n > 0 && (size_t)n < sizeof path && read_record(s, path, r) == NandWritePending &&
           r->backup_bound && !strcmp(image, r->backup))
            return true;
    }
    memset(r, 0, sizeof *r);
    return false;
}

static bool equal(const NandWriteRecord* a, const NandWriteRecord* b) {
    return a->config == b->config && a->source_bytes == b->source_bytes &&
           a->data_offset == b->data_offset && !memcmp(a->source_sha256, b->source_sha256, 32) &&
           a->backup_bound == b->backup_bound &&
           (!a->backup_bound || !memcmp(a->backup_sha256, b->backup_sha256, 32)) &&
           !strncmp(a->source, b->source, sizeof a->source) &&
           !strncmp(a->backup, b->backup, sizeof a->backup);
}
/* A copied pending record may still point to a legacy or external backup.
 * It remains readable but must never create a sidecar outside our data. */
static bool owned_backup(const char* path) {
    return nand_session_source_valid(path) &&
           !strncmp(path, ZF_DATA_DIR "/", sizeof(ZF_DATA_DIR)) && !strchr(path, '\\');
}
bool nand_write_begin(Storage* s, const NandWriteRecord* r) {
    uint8_t data[NAND_WRITE_RECORD_BYTES];
    if(!s || !r || !r->backup_bound || !owned_backup(r->backup) || !nand_write_encode(r, data) ||
       storage_common_stat(s, NAND_WRITE_PENDING, NULL) != FSE_NOT_EXIST)
        return false;
    File* f = storage_file_alloc(s);
    if(!f) return false;
    bool opened = storage_file_open(f, NAND_WRITE_PENDING, FSAM_WRITE, FSOM_CREATE_NEW);
    bool ok = opened && storage_file_get_error(f) == FSE_OK &&
              storage_file_write(f, data, sizeof data) == sizeof data &&
              storage_file_get_error(f) == FSE_OK && storage_file_size(f) == sizeof data &&
              storage_file_get_error(f) == FSE_OK && storage_file_sync(f) &&
              storage_file_get_error(f) == FSE_OK;
    bool closed = storage_file_close(f) && storage_file_get_error(f) == FSE_OK;
    storage_file_free(f);
    if(!ok || !closed) return false;
    NandWriteRecord loaded;
    return nand_write_load(s, &loaded) == NandWritePending && equal(r, &loaded);
}
bool nand_write_archive(Storage* s, const NandWriteRecord* r, bool verified) {
    NandWriteRecord loaded;
    if(!r || !owned_backup(r->backup) || (verified && !r->backup_bound) ||
       nand_write_load(s, &loaded) != NandWritePending || !equal(r, &loaded))
        return false;
    char path[NAND_SESSION_PATH + 24];
    snprintf(path, sizeof path, "%s.write-%s", r->backup, verified ? "verified" : "reviewed");
    uint8_t data[NAND_WRITE_RECORD_BYTES];
    if(!nand_write_encode(&loaded, data)) return false;
    FS_Error status = storage_common_stat(s, path, NULL);
    if(status == FSE_OK) {
        /* A prior attempt may have committed the archive before cleanup failed. */
        return read_record(s, path, &loaded) == NandWritePending && equal(r, &loaded) &&
               nand_write_load(s, &loaded) == NandWritePending && equal(r, &loaded) &&
               storage_common_remove(s, NAND_WRITE_PENDING) == FSE_OK &&
               storage_common_stat(s, NAND_WRITE_PENDING, NULL) == FSE_NOT_EXIST;
    }
    if(status != FSE_NOT_EXIST) return false;
    File* f = storage_file_alloc(s);
    if(!f) return false;
    bool opened = storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_NEW);
    bool ok = opened && storage_file_get_error(f) == FSE_OK &&
              storage_file_write(f, data, sizeof data) == sizeof data &&
              storage_file_get_error(f) == FSE_OK && storage_file_size(f) == sizeof data &&
              storage_file_get_error(f) == FSE_OK && storage_file_sync(f) &&
              storage_file_get_error(f) == FSE_OK;
    if(opened && (!storage_file_close(f) || storage_file_get_error(f) != FSE_OK)) ok = false;
    storage_file_free(f);
    /* Keep both paths on any failed check. Never use SDK copy/remove rename:
     * the uncertainty record must survive until its archive is verified. */
    return ok && read_record(s, path, &loaded) == NandWritePending && equal(r, &loaded) &&
           nand_write_load(s, &loaded) == NandWritePending && equal(r, &loaded) &&
           storage_common_remove(s, NAND_WRITE_PENDING) == FSE_OK &&
           storage_common_stat(s, NAND_WRITE_PENDING, NULL) == FSE_NOT_EXIST;
}
NandWriteBackupResult nand_write_check_backup(
    Storage* s,
    const NandWriteRecord* r,
    bool (*callback)(void*, uint32_t, uint32_t),
    void* ctx) {
    if(!s || !r) return NandWriteBackupInvalid;
    /* An older record can name a backup without proving which bytes it contained.
     * A file at that path may have been replaced since the write began. */
    if(!r->backup_bound) return NandWriteBackupLegacy;
    NandProgramPlan plan;
    if(!memchr(r->backup, 0, sizeof r->backup) || !nand_session_source_valid(r->backup) ||
       !nand_program_plan(r->config, r->source_bytes, r->data_offset, &plan))
        return NandWriteBackupInvalid;
    uint32_t bytes = plan.total_pages * plan.sector;
    File* file = storage_file_alloc(s);
    if(!file) return NandWriteBackupNoMemory;
    bool opened = nand_pub_open(file, r->backup, FSAM_READ, FSOM_OPEN_EXISTING);
    NandWriteBackupResult result = NandWriteBackupIoError;
    if(opened) {
        if(nand_pub_size(file) != bytes)
            result = NandWriteBackupChanged;
        else {
            uint8_t buffer[1056], digest[32];
            NandSha256 hash;
            nand_sha256_init(&hash);
            result = NandWriteBackupOk;
            for(uint32_t off = 0; off < bytes;) {
                if(callback && !callback(ctx, off, bytes)) {
                    result = NandWriteBackupCancelled;
                    break;
                }
                size_t n = bytes - off;
                if(n > sizeof buffer) n = sizeof buffer;
                if(nand_pub_read(file, buffer, n) != n) {
                    result = NandWriteBackupIoError;
                    break;
                }
                nand_sha256_update(&hash, buffer, n);
                off += (uint32_t)n;
            }
            if(result == NandWriteBackupOk) {
                nand_sha256_final(&hash, digest);
                if(memcmp(digest, r->backup_sha256, 32) || nand_pub_size(file) != bytes)
                    result = NandWriteBackupChanged;
            }
        }
    }
    bool closed = opened && nand_pub_close(file);
    storage_file_free(file);
    if(!closed) result = NandWriteBackupIoError;
    if(callback) {
        if(!callback(ctx, bytes, bytes)) result = NandWriteBackupCancelled;
        if(!callback(ctx, 0, 0)) result = NandWriteBackupCancelled;
    }
    return result;
}
static DialogMessageButton
    review_choice(DialogsApp* d, const NandWriteRecord* r, bool archive, bool checked) {
    DialogMessage* m = dialog_message_alloc();
    dialog_message_set_header(
        m, archive ? "Archive review?" : "Check SD write", 64, 0, AlignCenter, AlignTop);
    char text[80];
    if(archive) {
        snprintf(
            text,
            sizeof text,
            "Unlocks SD writes.\nNo data restored.\n%s",
            checked ? "Keep the backup." : "Backup unverified.");
    } else {
        NandProgramPlan plan;
        /* Decode already checked this geometry. Never infer console identity. */
        nand_program_plan(r->config, r->source_bytes, r->data_offset, &plan);
        snprintf(
            text,
            sizeof text,
            "%lu MiB %s\nLeave console off.\n%s",
            (unsigned long)(plan.total_pages / 2048),
            plan.emmc ? "eMMC area" : "NAND",
            checked         ? "More to archive" :
            r->backup_bound ? "Check backup first." :
                              "No saved hash.");
    }
    dialog_message_set_text(m, text, 64, 31, AlignCenter, AlignCenter);
    dialog_message_set_buttons(
        m,
        archive ? "Cancel" : "Keep",
        r->backup_bound && !archive ? "Check" : NULL,
        archive ? "Archive" : "More");
    DialogMessageButton button = dialog_message_show(d, m);
    dialog_message_free(m);
    return button;
}
void nand_write_review_action(
    Storage* s,
    DialogsApp* d,
    bool (*callback)(void*, uint32_t, uint32_t),
    void* ctx) {
    NandWriteRecord r;
    NandWriteState state = nand_write_load(s, &r);
    if(state == NandWriteMissing) {
        nand_notice(d, "Check SD write", "No pending SD write.");
        return;
    }
    if(state != NandWritePending) {
        nand_notice(
            d,
            "Record unreadable",
            "SD writes blocked.\nLeave console off.\nKeep write.pending\nand all backups.");
        return;
    }
    bool checked = false;
    for(;;) {
        DialogMessageButton button = review_choice(d, &r, false, checked);
        if(button == DialogMessageButtonCenter && r.backup_bound) {
            NandWriteBackupResult result = nand_write_check_backup(s, &r, callback, ctx);
            if(result == NandWriteBackupCancelled) {
                nand_notice(d, "Check cancelled", "SD write pending.\nNo backup verified.");
                return;
            }
            checked = result == NandWriteBackupOk;
            nand_notice(d, "Recorded backup", r.backup);
            nand_notice(
                d,
                checked ? "Backup matches" : "Check failed",
                checked ?
                    "Size and hash match.\nConsole not checked.\nKeep the backup.\nOpen this backup in\nConsole info. Choose\nCompare to console." :
                result == NandWriteBackupChanged ?
                    "Backup differs.\nDo not restore it.\nKeep all copies." :
                result == NandWriteBackupNoMemory ?
                    "Low memory.\nKeep the record.\nRestart the app." :
                    "Cannot read backup.\nCheck microSD card.\nKeep the record.");
            continue;
        }
        if(button == DialogMessageButtonRight) {
            char details[72];
            snprintf(
                details,
                sizeof details,
                "Config %08lX\nKeep both files.\nNo automatic resume.",
                (unsigned long)r.config);
            nand_notice(d, "Pending write", details);
            nand_notice(d, "Selected image", r.source);
            nand_notice(d, "Recorded backup", r.backup);
            if(review_choice(d, &r, true, checked) != DialogMessageButtonRight) return;
            if(nand_write_archive(s, &r, false))
                nand_notice(
                    d,
                    "Review archived",
                    "SD writes unlocked.\nNo data restored.\nKeep the backup.");
            else
                nand_notice(
                    d,
                    "Archive failed",
                    "Keep all backups.\nCheck SD write again\nbefore programming.");
        }
        return;
    }
}
