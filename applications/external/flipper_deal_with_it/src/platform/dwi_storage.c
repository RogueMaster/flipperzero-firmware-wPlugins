#include "include/platform/dwi_storage.h"

#include <furi.h>
#include <storage/storage.h>

#define CHUNK        64
#define SETTINGS_CAP 64

struct DwiStorage {
    Storage* storage;
    File* file;
    uint32_t next;
    uint8_t chunk[CHUNK];
    size_t pos;
    size_t len;
};

static bool next_byte(DwiStorage* s, uint8_t* out) {
    if(s->pos == s->len) {
        s->len = storage_file_read(s->file, s->chunk, sizeof(s->chunk));
        s->pos = 0;
        if(s->len == 0) {
            return false;
        }
    }
    *out = s->chunk[s->pos++];
    s->next++;
    return true;
}

DwiStorage* dwi_storage_open_corpus(DwiLang lang) {
    const char* path = lang == DwiLangEs ? APP_ASSETS_PATH("es.txt") : APP_ASSETS_PATH("en.txt");
    DwiStorage* s = malloc(sizeof(*s));
    s->storage = furi_record_open(RECORD_STORAGE);
    s->file = storage_file_alloc(s->storage);
    s->next = 0;
    s->pos = 0;
    s->len = 0;
    if(!storage_file_open(s->file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        dwi_storage_close(s);
        return NULL;
    }
    return s;
}

void dwi_storage_close(DwiStorage* s) {
    if(s == NULL) {
        return;
    }
    storage_file_close(s->file);
    storage_file_free(s->file);
    furi_record_close(RECORD_STORAGE);
    free(s);
}

bool dwi_storage_read_line(void* ctx, char* buf, size_t cap, uint32_t* offset_out) {
    DwiStorage* s = ctx;
    uint32_t start = s->next;
    size_t n = 0;
    uint8_t c;
    bool any = false;
    while(next_byte(s, &c)) {
        any = true;
        if(c == '\n') {
            break;
        }
        if(n + 1 < cap) {
            buf[n++] = (char)c;
        }
    }
    if(!any) {
        return false;
    }
    buf[n] = '\0';
    *offset_out = start;
    return true;
}

bool dwi_storage_line_at(void* ctx, uint32_t offset, char* buf, size_t cap) {
    DwiStorage* s = ctx;
    if(!storage_file_seek(s->file, offset, true)) {
        return false;
    }
    s->pos = 0;
    s->len = 0;
    s->next = offset;
    uint32_t ignored;
    return dwi_storage_read_line(s, buf, cap, &ignored);
}

bool dwi_storage_load_settings(DwiSettings* out) {
    dwi_settings_default(out);
    char buf[SETTINGS_CAP];
    size_t n = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, APP_DATA_PATH("settings.txt"), FSAM_READ, FSOM_OPEN_EXISTING)) {
        n = storage_file_read(file, buf, sizeof(buf) - 1);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    buf[n] = '\0';
    return n > 0 && dwi_settings_parse(buf, out);
}

bool dwi_storage_save_settings(const DwiSettings* s) {
    char buf[SETTINGS_CAP];
    size_t n = dwi_settings_write(s, buf, sizeof(buf));
    if(n == 0) {
        return false;
    }
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    File* file = storage_file_alloc(storage);
    bool ok =
        storage_file_open(file, APP_DATA_PATH("settings.txt"), FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
        storage_file_write(file, buf, n) == n;
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}
