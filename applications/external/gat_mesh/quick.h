#pragma once
#include "mesh_proto.h"
#include <storage/storage.h>

#define QUICK_CAP 16
typedef struct {
    uint8_t count;
    char items[QUICK_CAP][DRAFT_MAX + 1];
} Phrases;

static bool phrase_valid(const char* s) {
    bool content = false;
    for(unsigned i = 0; i <= DRAFT_MAX; i++) {
        if(!s[i]) {
            return content;
        }
        if(s[i] < ' ' || s[i] > '~') {
            return false;
        }
        content |= s[i] != ' ';
    }
    return false;
}

static bool phrases_io(Phrases* p, bool save) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    const char* path = APP_DATA_PATH("quick.bin");
    const char* temp = APP_DATA_PATH("quick.tmp");
    if(save) {
        storage_common_mkdir(storage, APP_DATA_PATH(""));
    }
    bool ok = storage_file_open(
        file,
        save ? temp : path,
        save ? FSAM_WRITE : FSAM_READ,
        save ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING);
    if(save) {
        ok = ok && storage_file_write(file, p, sizeof(*p)) == sizeof(*p) &&
             storage_file_sync(file);
        ok = storage_file_close(file) && ok;
        if(ok) {
            ok = storage_common_rename(storage, temp, path) == FSE_OK;
        }
    } else {
        if(ok) {
            ok = storage_file_size(file) == sizeof(*p) &&
                 storage_file_read(file, p, sizeof(*p)) == sizeof(*p) && p->count <= QUICK_CAP;
            for(unsigned i = 0; ok && i < p->count; i++) {
                ok = phrase_valid(p->items[i]);
            }
            if(!ok) {
                memset(p, 0, sizeof(*p));
            }
        } else if(storage_file_get_error(file) == FSE_NOT_EXIST) {
            *p = (Phrases){
                .count = 5,
                .items = {"OK", "On my way", "Where are you?", "I am here", "Thanks!"}};
            ok = true;
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

// A NULL replacement deletes one item. Commit only after the SD write succeeds.
static bool phrases_change(Phrases* p, unsigned index, const char* replacement) {
    if(index > p->count || index >= QUICK_CAP || (!replacement && index == p->count) ||
       (replacement && !phrase_valid(replacement))) {
        return false;
    }
    Phrases* next = malloc(sizeof(*next));
    *next = *p;
    if(replacement) {
        if(index == next->count) {
            next->count++;
        }
        memset(next->items[index], 0, sizeof(next->items[index]));
        strcpy(next->items[index], replacement);
    } else {
        next->count--;
        if(index < next->count) {
            memmove(
                next->items[index],
                next->items[index + 1],
                (next->count - index) * sizeof(next->items[0]));
        }
        memset(next->items[next->count], 0, sizeof(next->items[0]));
    }
    bool ok = phrases_io(next, true);
    if(ok) {
        *p = *next;
    }
    free(next);
    return ok;
}
