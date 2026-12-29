#pragma once
// The SD card is a folder on the computer.
#include <stdio.h>
#include "furi.h"

#define STORAGE_APP_DATA_PATH_PREFIX "/data"
#define APP_DATA_PATH(path)          STORAGE_APP_DATA_PATH_PREFIX "/" path
#define RECORD_STORAGE               "storage"

typedef enum {
    FSE_OK,
    FSE_INTERNAL,
} FS_Error;

typedef struct {
    int writes_left; // the card is full after this many written lines; -1 for never
    int renames_left;
    int failing_rename; // only this one fails: 1 is the next; 0 for none
} Storage;
extern Storage shim_storage;

typedef struct {
    void* dir;
} File;

const char* shim_path(const char* path); // where that is on the computer

FS_Error storage_common_mkdir(Storage* storage, const char* path);
FS_Error storage_common_rename(Storage* storage, const char* from, const char* to);
bool storage_simply_remove(Storage* storage, const char* path);
bool storage_simply_remove_recursive(Storage* storage, const char* path);
File* storage_file_alloc(Storage* storage);
void storage_file_free(File* file);
bool storage_dir_open(File* file, const char* path);
bool storage_dir_read(File* file, void* info, char* name, size_t size);
bool storage_dir_close(File* file);
