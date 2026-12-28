/* Host-test shim for <storage/storage.h>: same call signatures as the SDK. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Storage Storage;
typedef struct File File;

typedef struct {
    uint64_t size;
    uint32_t min_size;
    uint32_t timestamp;
    uint32_t mediatype;
    uint8_t flags;
} FileInfo;

typedef enum {
    FSE_OK = 0,
    FSE_NOT_READY,
    FSE_EXIST,
    FSE_NOT_EXIST,
    FSE_INVALID_PARAMETER,
    FSE_DENIED,
    FSE_INVALID_NAME,
    FSE_INTERNAL,
    FSE_NOT_IMPLEMENTED,
    FSE_ALREADY_OPEN,
    FSE_FS_NOT_MOUNTED,
} FS_Error;

#define FSF_DIRECTORY (1U << 0)

typedef enum {
    FSAM_READ = (1 << 0),
    FSAM_WRITE = (1 << 1),
    FSAM_READ_WRITE = (FSAM_READ | FSAM_WRITE),
} FS_AccessMode;

typedef enum {
    FSOM_OPEN_EXISTING = 0,
    FSOM_OPEN_ALWAYS,
    FSOM_OPEN_APPEND,
    FSOM_CREATE_NEW,
    FSOM_CREATE_ALWAYS,
} FS_OpenMode;

File* storage_file_alloc(Storage* storage);
void storage_file_free(File* file);
bool storage_file_open(
    File* file,
    const char* path,
    FS_AccessMode access_mode,
    FS_OpenMode open_mode);
bool storage_file_close(File* file);
bool storage_file_seek(File* file, uint32_t offset, bool from_start);
uint64_t storage_file_tell(File* file);
uint64_t storage_file_size(File* file);
bool storage_file_sync(File* file);
bool storage_file_eof(File* file);
size_t storage_file_read(File* file, void* buff, size_t bytes_to_read);
size_t storage_file_write(File* file, const void* buff, size_t bytes_to_write);

bool storage_dir_open(File* file, const char* path);
bool storage_dir_close(File* file);
bool storage_dir_read(File* file, FileInfo* fileinfo, char* name, size_t name_length);
bool storage_dir_rewind(File* file);

FS_Error storage_common_stat(Storage* storage, const char* path, FileInfo* fileinfo);
FS_Error storage_common_timestamp(Storage* storage, const char* path, uint32_t* timestamp);
FS_Error storage_common_mkdir(Storage* storage, const char* path);
FS_Error storage_common_remove(Storage* storage, const char* path);
FS_Error storage_common_rename(Storage* storage, const char* old_path, const char* new_path);
FS_Error storage_common_rename_safe(Storage* storage, const char* old_path, const char* new_path);
FS_Error storage_common_fs_info(
    Storage* storage,
    const char* fs_path,
    uint64_t* total_space,
    uint64_t* free_space);
void storage_simply_mkdir(Storage* storage, const char* path);
void storage_simply_remove(Storage* storage, const char* path);
void storage_simply_remove_recursive(Storage* storage, const char* path);
