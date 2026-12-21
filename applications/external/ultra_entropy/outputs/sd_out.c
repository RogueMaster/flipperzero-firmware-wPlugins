/* SD card output. SPDX-License-Identifier: MIT */
#include "outputs.h"

#include <furi_hal_rtc.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

struct SdOut {
    Storage* storage;
    File* file;
};

SdOut* sd_out_open(const char* prefix, char* name_out, size_t name_len) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    snprintf(
        name_out,
        name_len,
        "%s_%04u%02u%02u_%02u%02u%02u.bin",
        prefix,
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second);

    char path[96];
    snprintf(path, sizeof(path), "%s/%s", STORAGE_APP_DATA_PATH_PREFIX, name_out);

    SdOut* sd = malloc(sizeof(SdOut));
    sd->storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(sd->storage, STORAGE_APP_DATA_PATH_PREFIX);
    sd->file = storage_file_alloc(sd->storage);
    if(!storage_file_open(sd->file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(sd->file);
        furi_record_close(RECORD_STORAGE);
        free(sd);
        return NULL;
    }
    return sd;
}

bool sd_out_write(SdOut* sd, const uint8_t* data, size_t len) {
    return storage_file_write(sd->file, data, len) == len;
}

void sd_out_close(SdOut* sd) {
    storage_file_close(sd->file);
    storage_file_free(sd->file);
    furi_record_close(RECORD_STORAGE);
    free(sd);
}

/* ---- CryptoPro external gamma ------------------------------------------- */

struct GammaOut {
    Storage* storage;
    File* db[2];
    bool created; /* the directory is ours to remove */
    char dir[64];
};

static File* gamma_open_file(Storage* storage, const char* path) {
    File* f = storage_file_alloc(storage);
    if(!storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_NEW)) {
        storage_file_free(f);
        return NULL;
    }
    return f;
}

GammaOut* gamma_out_open(const char* set, char* name_out, size_t name_len) {
    snprintf(name_out, name_len, "gamma_%s", set);
    GammaOut* g = malloc(sizeof(GammaOut));
    memset(g, 0, sizeof(GammaOut));
    g->storage = furi_record_open(RECORD_STORAGE);
    snprintf(g->dir, sizeof(g->dir), "%s/%s", STORAGE_APP_DATA_PATH_PREFIX, name_out);
    storage_simply_mkdir(g->storage, STORAGE_APP_DATA_PATH_PREFIX);

    char path[96];
    bool ok = !storage_file_exists(g->storage, g->dir) && storage_simply_mkdir(g->storage, g->dir);
    g->created = ok;
    if(ok) {
        snprintf(path, sizeof(path), "%s/kpim", g->dir);
        File* f = gamma_open_file(g->storage, path);
        ok = f && storage_file_write(f, set, strlen(set)) == strlen(set);
        if(f) {
            storage_file_close(f);
            storage_file_free(f);
        }
    }
    for(int i = 0; i < 2 && ok; i++) {
        snprintf(path, sizeof(path), "%s/db%d", g->dir, i + 1);
        ok = storage_simply_mkdir(g->storage, path);
        if(ok) {
            snprintf(path, sizeof(path), "%s/db%d/kis_1", g->dir, i + 1);
            g->db[i] = gamma_open_file(g->storage, path);
            ok = g->db[i] != NULL;
        }
    }
    if(!ok) {
        gamma_out_close(g, false);
        return NULL;
    }
    return g;
}

bool gamma_out_write(GammaOut* g, const uint8_t* data, size_t len) {
    return storage_file_write(g->db[0], data, len) == len &&
           storage_file_write(g->db[1], data, len) == len;
}

void gamma_out_close(GammaOut* g, bool keep) {
    for(int i = 0; i < 2; i++) {
        if(g->db[i]) {
            storage_file_close(g->db[i]);
            storage_file_free(g->db[i]);
        }
    }
    if(!keep && g->created) storage_simply_remove_recursive(g->storage, g->dir);
    furi_record_close(RECORD_STORAGE);
    memset(g, 0, sizeof(GammaOut));
    free(g);
}
