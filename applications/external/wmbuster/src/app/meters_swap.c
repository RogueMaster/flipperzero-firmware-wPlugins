/* Replacing meters.csv in a way that survives a crash: see meters_swap.h. */

#include "meters_swap.h"

#include <toolbox/crc32_calc.h>

/* Contents of the .ok file. */
typedef struct {
    uint32_t size;
    uint32_t crc;
} Stamp;

static bool read_stamp(File* file, const char* path, Stamp* out) {
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_close(file);
        return false;
    }
    bool ok = storage_file_read(file, out, sizeof(*out)) == sizeof(*out);
    storage_file_close(file);
    /* A list is never empty, a file of lost clusters may be all zeroes. */
    return ok && out->size > 0;
}

static bool matches(File* file, const char* path, const Stamp* stamp) {
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_size(file) == stamp->size;
    uint32_t crc = 0, size = 0;
    while(ok) {
        uint8_t buf[256];
        size_t n = storage_file_read(file, buf, sizeof(buf));
        if(n == 0) break;
        crc = crc32_calc_buffer(crc, buf, n);
        size += n;
    }
    storage_file_close(file);
    return ok && size == stamp->size && crc == stamp->crc;
}

static bool write_stamp(Storage* storage, const char* path, const Stamp* stamp) {
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, stamp, sizeof(*stamp)) == sizeof(*stamp);
    if(!storage_file_close(file)) ok = false;
    storage_file_free(file);
    return ok;
}

static bool gone(FS_Error e) {
    return e == FSE_OK || e == FSE_NOT_EXIST;
}

/* .tmp is complete and vouched for. Cut short, this can be repeated. */
static bool move(Storage* storage, const MetersSwapPaths* paths) {
    if(storage_common_rename(storage, paths->tmp, paths->csv) != FSE_OK) return false;
    storage_common_remove(storage, paths->ok); /* left behind, it matches nothing */
    return true;
}

const char* meters_swap_settle(Storage* storage, const MetersSwapPaths* paths) {
    File* file = storage_file_alloc(storage);
    Stamp stamp;
    bool pending = read_stamp(file, paths->ok, &stamp) && matches(file, paths->tmp, &stamp);
    storage_file_free(file);
    return (pending && !move(storage, paths)) ? paths->tmp : paths->csv;
}

bool meters_swap_begin(MetersSwap* s, Storage* storage, const MetersSwapPaths* paths) {
    if(meters_swap_settle(storage, paths) != paths->csv) return false;
    *s = (MetersSwap){.paths = paths, .storage = storage, .file = storage_file_alloc(storage)};
    if(storage_file_open(s->file, paths->tmp, FSAM_WRITE, FSOM_CREATE_ALWAYS)) return true;
    storage_file_close(s->file);
    storage_file_free(s->file);
    return false;
}

bool meters_swap_write(void* ctx, const void* buf, size_t n) {
    MetersSwap* s = ctx;
    if(storage_file_write(s->file, buf, n) != n) return false;
    s->crc = crc32_calc_buffer(s->crc, buf, n);
    s->size += n;
    return true;
}

bool meters_swap_end(MetersSwap* s, bool good) {
    if(!storage_file_close(s->file)) good = false;
    storage_file_free(s->file);
    const Stamp stamp = {.size = s->size, .crc = s->crc};
    if(good && write_stamp(s->storage, s->paths->ok, &stamp)) return move(s->storage, s->paths);
    /* .ok first: without it .tmp counts for nothing. */
    storage_common_remove(s->storage, s->paths->ok);
    storage_common_remove(s->storage, s->paths->tmp);
    return false;
}

bool meters_swap_clear(Storage* storage, const MetersSwapPaths* paths) {
    /* In this order: .tmp with its .ok would come back as the list. */
    bool ok = gone(storage_common_remove(storage, paths->ok));
    if(!gone(storage_common_remove(storage, paths->tmp))) ok = false;
    if(!gone(storage_common_remove(storage, paths->csv))) ok = false;
    return ok;
}
