#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct Storage {
    int unused;
} Storage;
typedef struct File File;
typedef enum {
    FSE_OK,
    FSE_EXIST,
    FSE_NOT_EXIST,
    FSE_ERROR
} FS_Error;
typedef enum {
    FSAM_WRITE,
    FSAM_READ
} FS_AccessMode;
typedef enum {
    FSOM_CREATE_NEW,
    FSOM_OPEN_EXISTING
} FS_OpenMode;
File* storage_file_alloc(Storage*);
void storage_file_free(File*);
bool storage_file_is_open(File*);
bool storage_file_open(File*, const char*, FS_AccessMode, FS_OpenMode);
bool storage_file_close(File*);
size_t storage_file_write(File*, const void*, size_t);
size_t storage_file_read(File*, void*, size_t);
FS_Error storage_common_remove(Storage*, const char*);
bool storage_file_sync(File*);
uint64_t storage_file_size(File*);
FS_Error storage_common_mkdir(Storage*, const char*);
FS_Error storage_common_fs_info(Storage*, const char*, uint64_t*, uint64_t*);
bool storage_common_exists(Storage*, const char*);
FS_Error storage_common_rename(Storage*, const char*, const char*);
