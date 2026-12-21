#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Storage {
    uint64_t free_bytes;
    bool fail_index_writes;
    bool fail_manifest_writes;
    bool fail_data_writes;
    bool short_data_writes;
    bool fail_data_sync;
    bool fail_manifest_sync;
    unsigned renames_before_failure; /* 0 never fails; n fails the nth rename from now. */
    unsigned data_bytes_written;
    /* Power-cut model: the nth change to the card from now, and every one after it, fails
       and leaves the card untouched. 0 never cuts. */
    unsigned changes_before_cut;
    unsigned changes;
    bool cut;
    bool skip_fsync;
} Storage;
typedef struct File File;

typedef enum { FSAM_READ = 1, FSAM_WRITE = 2, FSAM_READ_WRITE = 3 } FS_AccessMode;
typedef enum {
    FSOM_OPEN_EXISTING = 1,
    FSOM_OPEN_ALWAYS = 2,
    FSOM_CREATE_NEW = 8,
    FSOM_CREATE_ALWAYS = 16,
} FS_OpenMode;
typedef enum { FSE_OK = 0, FSE_NOT_EXIST = 1, FSE_EXIST = 2 } FS_Error;
typedef struct {
    uint64_t size;
} FileInfo;

/* When set, paths under /ext map into this host directory. */
extern const char* storage_mock_root;

File* storage_file_alloc(Storage* storage);
void storage_file_free(File* file);
bool storage_file_open(File* file, const char* path, FS_AccessMode access, FS_OpenMode mode);
bool storage_file_close(File* file);
bool storage_file_is_open(File* file);
bool storage_file_seek(File* file, uint32_t offset, bool from_start);
size_t storage_file_read(File* file, void* out, size_t length);
size_t storage_file_write(File* file, const void* data, size_t length);
bool storage_file_sync(File* file);
uint64_t storage_file_size(File* file);
uint64_t storage_file_tell(File* file);
bool storage_file_truncate(File* file);
bool storage_file_exists(Storage* storage, const char* path);
FS_Error storage_common_remove(Storage* storage, const char* path);
FS_Error storage_common_stat(Storage* storage, const char* path, FileInfo* info);
FS_Error storage_common_mkdir(Storage* storage, const char* path);
FS_Error storage_common_rename(Storage* storage, const char* old_path, const char* new_path);
FS_Error storage_common_fs_info(
    Storage* storage,
    const char* path,
    uint64_t* total,
    uint64_t* free_bytes);
