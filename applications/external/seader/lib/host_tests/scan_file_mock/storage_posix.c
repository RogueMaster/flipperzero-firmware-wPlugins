#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif

/* POSIX-backed storage for the scan host tests, with switchable write, sync and rename faults. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <storage/storage.h>

const char* storage_mock_root;

/* Paths under /ext are redirected to storage_mock_root when a test sets one. */
static const char* storage_mock_path(const char* path, char mapped[256]) {
    if(!storage_mock_root || strncmp(path, "/ext/", 5) != 0) return path;
    int length = snprintf(mapped, 256, "%s/%s", storage_mock_root, path + 5);
    assert(length > 0 && length < 256);
    return mapped;
}

struct File {
    FILE* stream;
    Storage* storage;
    bool index;
    bool manifest;
    bool data;
};

/* Counts one change to the card. False once the modelled power cut has happened. */
static bool storage_change(Storage* storage) {
    storage->changes++;
    if(storage->changes_before_cut && storage->changes >= storage->changes_before_cut)
        storage->cut = true;
    return !storage->cut;
}

File* storage_file_alloc(Storage* storage) {
    File* file = calloc(1, sizeof(File));
    if(file) file->storage = storage;
    return file;
}

void storage_file_free(File* file) {
    free(file);
}

bool storage_file_open(File* file, const char* path, FS_AccessMode access_mode, FS_OpenMode mode) {
    char mapped[256];
    path = storage_mock_path(path, mapped);
    size_t length = strlen(path);
    file->index = length >= 4 && strcmp(path + length - 4, ".idx") == 0;
    file->manifest = length >= 9 && strcmp(path + length - 9, ".manifest") == 0;
    file->data = length >= 2 && path[length - 2] == '.' &&
                 (path[length - 1] == '0' || path[length - 1] == '1');
    if(mode == FSOM_CREATE_NEW && access(path, F_OK) == 0) return false;
    if((mode == FSOM_CREATE_ALWAYS || mode == FSOM_CREATE_NEW ||
        (mode == FSOM_OPEN_ALWAYS && access(path, F_OK) != 0)) &&
       !storage_change(file->storage))
        return false;
    if(mode == FSOM_CREATE_ALWAYS || mode == FSOM_CREATE_NEW)
        file->stream = fopen(path, "w+b");
    else if(mode == FSOM_OPEN_ALWAYS) {
        file->stream = fopen(path, "r+b");
        if(!file->stream) file->stream = fopen(path, "w+b");
    } else
        file->stream = fopen(path, access_mode == FSAM_READ ? "rb" : "r+b");
    return file->stream != NULL;
}

bool storage_file_close(File* file) {
    if(!file->stream) return false;
    bool ok = fclose(file->stream) == 0;
    file->stream = NULL;
    return ok;
}

bool storage_file_is_open(File* file) {
    return file->stream != NULL;
}

bool storage_file_seek(File* file, uint32_t offset, bool from_start) {
    return fseek(file->stream, offset, from_start ? SEEK_SET : SEEK_CUR) == 0;
}

size_t storage_file_read(File* file, void* out, size_t length) {
    return fread(out, 1, length, file->stream);
}

size_t storage_file_write(File* file, const void* data, size_t length) {
    if(!storage_change(file->storage)) return 0;
    if((file->index && file->storage->fail_index_writes) ||
       (file->manifest && file->storage->fail_manifest_writes) ||
       (file->data && file->storage->fail_data_writes))
        return 0;
    if(file->data && file->storage->short_data_writes && length)
        return fwrite(data, 1, length - 1, file->stream);
    if(file->data) file->storage->data_bytes_written += (unsigned)length;
    return fwrite(data, 1, length, file->stream);
}

bool storage_file_sync(File* file) {
    if(!storage_change(file->storage)) return false;
    bool ok = fflush(file->stream) == 0 &&
              (file->storage->skip_fsync || fsync(fileno(file->stream)) == 0);
    return ok && !(file->data && file->storage->fail_data_sync) &&
           !(file->manifest && file->storage->fail_manifest_sync);
}

uint64_t storage_file_size(File* file) {
    long position = ftell(file->stream);
    assert(position >= 0 && fseek(file->stream, 0, SEEK_END) == 0);
    long size = ftell(file->stream);
    assert(size >= 0 && fseek(file->stream, position, SEEK_SET) == 0);
    return (uint64_t)size;
}

uint64_t storage_file_tell(File* file) {
    long position = ftell(file->stream);
    assert(position >= 0);
    return (uint64_t)position;
}

bool storage_file_truncate(File* file) {
    if(!storage_change(file->storage)) return false;
    return ftruncate(fileno(file->stream), ftell(file->stream)) == 0;
}

bool storage_file_exists(Storage* storage, const char* path) {
    (void)storage;
    char mapped[256];
    path = storage_mock_path(path, mapped);
    return access(path, F_OK) == 0;
}

FS_Error storage_common_remove(Storage* storage, const char* path) {
    if(!storage_change(storage)) return FSE_NOT_EXIST;
    char mapped[256];
    path = storage_mock_path(path, mapped);
    return remove(path) == 0 ? FSE_OK : FSE_NOT_EXIST;
}

FS_Error storage_common_rename(Storage* storage, const char* old_path, const char* new_path) {
    if(storage->renames_before_failure && --storage->renames_before_failure == 0)
        return FSE_NOT_EXIST;
    if(!storage_change(storage)) return FSE_NOT_EXIST;
    char mapped_old[256], mapped_new[256];
    old_path = storage_mock_path(old_path, mapped_old);
    new_path = storage_mock_path(new_path, mapped_new);
    return rename(old_path, new_path) == 0 ? FSE_OK : FSE_NOT_EXIST;
}

FS_Error storage_common_fs_info(
    Storage* storage,
    const char* path,
    uint64_t* total,
    uint64_t* free_bytes) {
    (void)path;
    *total = 100000000;
    *free_bytes = storage->free_bytes;
    return FSE_OK;
}

FS_Error storage_common_stat(Storage* storage, const char* path, FileInfo* info) {
    (void)storage;
    (void)info;
    char mapped[256];
    return access(storage_mock_path(path, mapped), F_OK) == 0 ? FSE_OK : FSE_NOT_EXIST;
}

FS_Error storage_common_mkdir(Storage* storage, const char* path) {
    (void)storage;
    char mapped[256];
    path = storage_mock_path(path, mapped);
    if(access(path, F_OK) == 0) return FSE_EXIST;
    return mkdir(path, 0700) == 0 ? FSE_OK : FSE_NOT_EXIST;
}
