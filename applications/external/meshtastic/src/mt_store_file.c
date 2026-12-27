// SPDX-License-Identifier: GPL-3.0-only
#include "mt_store_file.h"

#include <furi.h>

#define TAG "MtStore"

struct MtStoreFile {
    File* file;
    FuriMutex* mutex;
};

#define MT_STORE_PATH_NEW APP_DATA_PATH("nodes.db.new")

static bool mt_store_file_header(File* file) {
    uint8_t header[MT_STORE_HEADER] = {'M', 'T', 'N', 'D', MT_STORE_VERSION, 0, 0, 0};
    uint32_t slots = MT_STORE_SLOTS, record = MT_STORE_RECORD;
    memcpy(header + 8, &slots, 4);
    memcpy(header + 12, &record, 4);
    return storage_file_write(file, header, sizeof(header)) == sizeof(header);
}

static bool mt_store_file_make(File* file) {
    if(!mt_store_file_header(file)) return false;
    // Empty slots are zeros: written, because a file grown by seeking holds whatever the
    // card had there.
    uint8_t* zeros = malloc(1024);
    memset(zeros, 0, 1024);
    bool ok = true;
    for(uint32_t i = 0; i < MT_STORE_SLOTS * MT_STORE_RECORD / 1024 && ok; i++) {
        ok = storage_file_write(file, zeros, 1024) == 1024;
    }
    free(zeros);
    return ok;
}

// A version 1 file (open, just past its header) into a version 2 one at `to`: each record
// grown to the new size, in the same slot, its new fields zero.
static bool mt_store_file_grow(File* from, File* to) {
    if(!mt_store_file_header(to)) return false;
    uint8_t* old = malloc(16 * MT_STORE_RECORD_V1);
    MtStoreRecord* grown = malloc(16 * MT_STORE_RECORD);
    bool ok = true;
    for(uint32_t slot = 0; slot < MT_STORE_SLOTS && ok; slot += 16) {
        ok = storage_file_read(from, old, 16 * MT_STORE_RECORD_V1) == 16 * MT_STORE_RECORD_V1;
        memset(grown, 0, 16 * MT_STORE_RECORD);
        for(uint32_t i = 0; i < 16 && ok; i++) {
            memcpy(&grown[i], old + i * MT_STORE_RECORD_V1, MT_STORE_RECORD_V1);
            grown[i].metrics = 0; // version 1's reserved byte
        }
        ok = ok && storage_file_write(to, grown, 16 * MT_STORE_RECORD) == 16 * MT_STORE_RECORD;
    }
    free(grown);
    free(old);
    return ok;
}

// The header's version, or 0 when it is not a node store this app can use.
static uint8_t mt_store_file_version(File* file) {
    uint8_t header[MT_STORE_HEADER];
    uint32_t slots = 0, record = 0;
    if(storage_file_read(file, header, sizeof(header)) != sizeof(header)) return 0;
    if(memcmp(header, "MTND", 4) != 0) return 0;
    memcpy(&slots, header + 8, 4);
    memcpy(&record, header + 12, 4);
    if(slots != MT_STORE_SLOTS) return 0;
    uint8_t version = header[4];
    uint32_t want = version == 1                ? MT_STORE_RECORD_V1 :
                    version == MT_STORE_VERSION ? MT_STORE_RECORD :
                                                  0;
    if(!want || record != want) return 0;
    if(storage_file_size(file) < MT_STORE_HEADER + (uint64_t)MT_STORE_SLOTS * want) return 0;
    return version;
}

MtStoreFile* mt_store_file_open(Storage* storage) {
    File* file = storage_file_alloc(storage);
    bool ok = false, closed = false;
    // (A file is closed after an open that failed too: the Flipper's storage wants that.)
    if(storage_file_open(file, MT_STORE_PATH, FSAM_READ_WRITE, FSOM_OPEN_EXISTING)) {
        uint8_t version = mt_store_file_version(file);
        if(version == MT_STORE_VERSION) {
            ok = true;
        } else if(version == 1) {
            // Grown into a new file, which then takes the old one's name: a card pulled
            // halfway leaves the old file whole.
            FURI_LOG_I(TAG, "growing %s to version %u", MT_STORE_PATH, MT_STORE_VERSION);
            File* to = storage_file_alloc(storage);
            bool grown =
                storage_file_open(to, MT_STORE_PATH_NEW, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                mt_store_file_grow(file, to);
            storage_file_close(to);
            storage_file_free(to);
            storage_file_close(file);
            if(grown) {
                grown = storage_common_remove(storage, MT_STORE_PATH) == FSE_OK &&
                        storage_common_rename(storage, MT_STORE_PATH_NEW, MT_STORE_PATH) == FSE_OK;
            }
            if(!grown) storage_common_remove(storage, MT_STORE_PATH_NEW);
            FURI_LOG_I(TAG, "%s", grown ? "grown" : "could not be grown");
            closed = !grown; // else opened again just below, to be closed if that fails
            ok = grown &&
                 storage_file_open(file, MT_STORE_PATH, FSAM_READ_WRITE, FSOM_OPEN_EXISTING) &&
                 mt_store_file_version(file) == MT_STORE_VERSION;
        }
    }
    if(!ok && !closed) storage_file_close(file);
    if(!ok) {
        FURI_LOG_I(TAG, "making %s", MT_STORE_PATH);
        ok = storage_file_open(file, MT_STORE_PATH, FSAM_READ_WRITE, FSOM_CREATE_ALWAYS) &&
             mt_store_file_make(file);
        FURI_LOG_I(TAG, "%s", ok ? "made" : "could not be made");
    }
    if(!ok) {
        storage_file_close(file);
        storage_file_free(file);
        return NULL;
    }
    MtStoreFile* store = malloc(sizeof(MtStoreFile));
    store->file = file;
    store->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    return store;
}

void mt_store_file_close(MtStoreFile* store) {
    if(!store) return;
    storage_file_close(store->file);
    storage_file_free(store->file);
    furi_mutex_free(store->mutex);
    free(store);
}

static bool mt_store_file_read(MtStoreFile* store, uint32_t slot, MtStoreRecord* r) {
    return storage_file_seek(store->file, MT_STORE_HEADER + slot * MT_STORE_RECORD, true) &&
           storage_file_read(store->file, r, MT_STORE_RECORD) == MT_STORE_RECORD;
}

// Call with the mutex held. The slot that has num, or the first empty one on its way;
// -1 when the table is full or the card fails.
static int32_t mt_store_file_find(MtStoreFile* store, uint32_t num, MtStoreRecord* r) {
    uint32_t slot = mt_store_home(num);
    for(uint32_t i = 0; i < MT_STORE_SLOTS; i++, slot = (slot + 1) % MT_STORE_SLOTS) {
        if(!mt_store_file_read(store, slot, r)) return -1;
        if(r->num == num || r->num == 0) return (int32_t)slot;
    }
    return -1;
}

bool mt_store_file_put(MtStoreFile* store, const MtStoreRecord* now) {
    if(!store || !now->num) return false;
    MtStoreRecord r;
    furi_mutex_acquire(store->mutex, FuriWaitForever);
    int32_t slot = mt_store_file_find(store, now->num, &r);
    bool ok = false;
    if(slot >= 0) {
        mt_store_merge(&r, now);
        ok = storage_file_seek(
                 store->file, MT_STORE_HEADER + (uint32_t)slot * MT_STORE_RECORD, true) &&
             storage_file_write(store->file, &r, MT_STORE_RECORD) == MT_STORE_RECORD;
    }
    furi_mutex_release(store->mutex);
    return ok;
}

bool mt_store_file_get(MtStoreFile* store, uint32_t num, MtStoreRecord* out) {
    if(!store || !num) return false;
    furi_mutex_acquire(store->mutex, FuriWaitForever);
    int32_t slot = mt_store_file_find(store, num, out);
    furi_mutex_release(store->mutex);
    return slot >= 0 && out->num == num;
}

void mt_store_file_scan(
    MtStoreFile* store,
    void (*callback)(void* context, const MtStoreRecord* record),
    void* context) {
    if(!store) return;
    MtStoreRecord* chunk = malloc(16 * MT_STORE_RECORD); // two kilobytes at a time
    furi_mutex_acquire(store->mutex, FuriWaitForever);
    if(storage_file_seek(store->file, MT_STORE_HEADER, true)) {
        for(uint32_t slot = 0; slot < MT_STORE_SLOTS; slot += 16) {
            if(storage_file_read(store->file, chunk, 16 * MT_STORE_RECORD) != 16 * MT_STORE_RECORD)
                break;
            for(uint32_t i = 0; i < 16; i++) {
                if(chunk[i].num) callback(context, &chunk[i]);
            }
        }
    }
    furi_mutex_release(store->mutex);
    free(chunk);
}
