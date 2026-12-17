/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_state.h"
#include "../app/nand_sha256.h"
#include <stdio.h>
#include <string.h>

#if defined(__arm__) && defined(__ELF__)
#define STATE __attribute__((section(".zf_state"), noinline))
#else
#define STATE
#endif
#define SETTINGS    ZF_ROOT "/.zf-prefs"
#define LABEL_BYTES (ZfStemMax + sizeof(".nand"))

/* Fixed-size records with a versioned tag and digest. Only non-authoritative
 * UI data lives here. A damaged pending marker still requires attention. */
static STATE bool record(
    Storage* s,
    const char* path,
    const char tag[4],
    void* data,
    size_t n,
    bool save,
    bool exclusive) {
    File* f = storage_file_alloc(s);
    if(!f) return false;
    bool ok = storage_file_open(
                  f,
                  path,
                  save ? FSAM_WRITE : FSAM_READ,
                  !save     ? FSOM_OPEN_EXISTING :
                  exclusive ? FSOM_CREATE_NEW :
                              FSOM_CREATE_ALWAYS) &&
              storage_file_get_error(f) == FSE_OK;
    uint8_t hash[32], stored[32];
    char version[4];
    if(ok && !save) {
        ok = storage_file_size(f) == n + 36 && storage_file_get_error(f) == FSE_OK &&
             storage_file_read(f, version, 4) == 4 && storage_file_get_error(f) == FSE_OK &&
             !memcmp(version, tag, 4) && storage_file_read(f, data, n) == n &&
             storage_file_get_error(f) == FSE_OK && storage_file_read(f, stored, 32) == 32 &&
             storage_file_get_error(f) == FSE_OK;
    }
    if(ok) {
        NandSha256 sha;
        nand_sha256_init(&sha);
        nand_sha256_update(&sha, (const uint8_t*)tag, 4);
        nand_sha256_update(&sha, data, n);
        nand_sha256_final(&sha, hash);
        if(save)
            ok = storage_file_write(f, tag, 4) == 4 && storage_file_get_error(f) == FSE_OK &&
                 storage_file_write(f, data, n) == n && storage_file_get_error(f) == FSE_OK &&
                 storage_file_write(f, hash, 32) == 32 && storage_file_get_error(f) == FSE_OK &&
                 storage_file_sync(f) && storage_file_get_error(f) == FSE_OK;
        else
            ok = !memcmp(hash, stored, sizeof(hash));
    }
    if(!storage_file_close(f) || storage_file_get_error(f) != FSE_OK) ok = false;
    storage_file_free(f);
    return ok;
}

static bool line(const char* s, size_t n) {
    for(size_t i = 0; i < n; ++i) {
        if(!s[i]) return true;
        if(s[i] < 32 || s[i] > 126) return false;
    }
    return false;
}

STATE bool zf_preferences(Storage* s, ZfPreferences* p, bool save) {
    bool ok = save || record(s, SETTINGS, "ZFP1", p, sizeof(*p), false, false);
    ok = ok && p->gpio <= 1 && p->details <= 1 && p->vibrate <= 1 && p->remember <= 1 &&
         (!*p->directory ||
          (p->remember && line(p->directory, sizeof(p->directory)) &&
           (!strcmp(p->directory, "/ext") || nand_session_source_valid(p->directory))));
    if(!save && !ok) *p = (ZfPreferences){0};
    return ok && (!save || record(s, SETTINGS, "ZFP1", p, sizeof(*p), true, false));
}

STATE bool zf_history(Storage* s, const char* folder, ZfHistory* h, const char* event) {
    if(!zf_folder_path(folder)) return false;
    char path[64];
    snprintf(path, sizeof(path), "%s/.zf-log", folder);
    bool ok = record(s, path, "ZFH1", h, sizeof(*h), false, false);
    for(unsigned i = 0; ok && i < 3; ++i)
        ok = line(h->rows[i], sizeof(h->rows[i]));
    if(!ok) *h = (ZfHistory){0};
    if(!event) return ok;
    if(!line(event, sizeof(h->rows[0]))) return false;
    memmove(h->rows[1], h->rows[0], 2 * sizeof(h->rows[0]));
    snprintf(h->rows[0], sizeof(h->rows[0]), "%s", event);
    return record(s, path, "ZFH1", h, sizeof(*h), true, false);
}

STATE FS_Error zf_legacy_write_status(Storage* s) {
    // Never clear or update an interrupted operation in the previous library.
    FS_Error status = storage_common_stat(s, ZF_LEGACY_DIR "/write.pending", NULL);
    if(status != FSE_NOT_EXIST) return status;
    return storage_common_stat(s, ZF_LEGACY_DIR "/.pc-pending", NULL);
}

STATE bool zf_pc_marker(Storage* s, char* label, bool create) {
    char name[LABEL_BYTES] = {0};
    if(create) {
        if(!*label || !line(label, sizeof(name))) return false;
        strcpy(name, label);
        if(!record(s, ZF_PC_PENDING, "ZFU1", name, sizeof(name), true, true)) return false;
    }
    if(!record(s, ZF_PC_PENDING, "ZFU1", name, sizeof(name), false, false) ||
       !line(name, sizeof(name)) || !name[0])
        return false;
    if(create) return !strcmp(name, label);
    strcpy(label, name);
    return true;
}
