#include "study_asset.h"
#include <furi.h>
#include <storage/storage.h>
#include <stdint.h>
#include <string.h>
#ifdef STUDY_ASSET_HOST
#include <stdio.h>
#include <stdlib.h>
#endif

/* DMS1 v1, explicit little-endian fields. Index and text remain on SD. */
#define RECORD_COUNT (STUDY_LESSONS * 2u * 3u)
#define HEADER_SIZE  16u
#define INDEX_SIZE   12u
#define DATA_START   (HEADER_SIZE + RECORD_COUNT * INDEX_SIZE)
static uint16_t le16(const uint8_t* b) {
    return (uint16_t)b[0] | ((uint16_t)b[1] << 8);
}
static uint32_t le32(const uint8_t* b) {
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
           ((uint32_t)b[3] << 24);
}
static uint32_t checksum(const uint8_t* b, unsigned n) {
    uint32_t h = 2166136261u;
    while(n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}
#ifdef STUDY_ASSET_HOST
typedef struct {
    FILE* f;
} Reader;
static bool read_at(Reader* r, uint32_t offset, uint8_t* b, size_t n) {
    return fseek(r->f, (long)offset, SEEK_SET) == 0 && fread(b, 1, n, r->f) == n;
}
#else
typedef struct {
    Storage* s;
    File* f;
} Reader;
static bool read_at(Reader* r, uint32_t offset, uint8_t* b, size_t n) {
    return storage_file_seek(r->f, offset, true) && storage_file_read(r->f, b, n) == n;
}
#endif
static bool record(Reader* r, uint32_t total, unsigned id, char out[STUDY_RECORD_CAP]) {
    uint8_t index[INDEX_SIZE];
    if(id >= RECORD_COUNT || !read_at(r, HEADER_SIZE + id * INDEX_SIZE, index, sizeof index))
        return false;
    uint32_t offset = le32(index), expected = le32(index + 8);
    unsigned len = le16(index + 4);
    if(le16(index + 6) || len < 2 || len > STUDY_RECORD_CAP || offset < DATA_START ||
       offset > total || len > total - offset)
        return false;
    if(!read_at(r, offset, (uint8_t*)out, len) || out[len - 1] || memchr(out, 0, len - 1) ||
       checksum((const uint8_t*)out, len) != expected)
        return false;
    return true;
}
static bool load(
    Reader* r,
    uint64_t size,
    unsigned ordinal,
    bool polish,
    bool example,
    char first[STUDY_RECORD_CAP],
    char second[STUDY_RECORD_CAP]) {
    uint8_t h[HEADER_SIZE];
    if(ordinal >= STUDY_LESSONS || size > UINT32_MAX || size < DATA_START ||
       !read_at(r, 0, h, sizeof h) || memcmp(h, "DMS1", 4) || le16(h + 4) != 1 ||
       le16(h + 6) != RECORD_COUNT || le32(h + 8) != size || le32(h + 12) != 0)
        return false;
    unsigned id = (ordinal * 2 + (polish ? 1u : 0u)) * 3;
    if(!example) return record(r, (uint32_t)size, id, first);
    return record(r, (uint32_t)size, id + 2, first) && record(r, (uint32_t)size, id + 1, second);
}
bool study_asset_load(
    unsigned ordinal,
    bool polish,
    bool example,
    char first[STUDY_RECORD_CAP],
    char second[STUDY_RECORD_CAP]) {
    first[0] = second[0] = 0;
    bool ok = false;
#ifdef STUDY_ASSET_HOST
    const char* path = getenv("DRMOSFET_STUDY_ASSET");
    Reader r = {fopen(path ? path : "assets/study.bin", "rb")};
    if(r.f) {
        if(fseek(r.f, 0, SEEK_END) == 0) {
            long size = ftell(r.f);
            if(size >= 0) ok = load(&r, (uint64_t)size, ordinal, polish, example, first, second);
        }
        fclose(r.f);
    }
#else
    Reader r = {furi_record_open(RECORD_STORAGE), NULL};
    r.f = storage_file_alloc(r.s);
    if(storage_file_open(r.f, APP_ASSETS_PATH("study.bin"), FSAM_READ, FSOM_OPEN_EXISTING))
        ok = load(&r, storage_file_size(r.f), ordinal, polish, example, first, second);
    storage_file_close(r.f);
    storage_file_free(r.f);
    furi_record_close(RECORD_STORAGE);
#endif
    if(!ok) first[0] = second[0] = 0;
    return ok;
}
