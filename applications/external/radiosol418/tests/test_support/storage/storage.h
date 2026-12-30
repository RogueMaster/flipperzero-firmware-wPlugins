#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
typedef void Storage;
typedef struct {
    size_t position;
    int error;
} File;
enum {
    FSAM_READ,
    FSAM_WRITE,
    FSOM_OPEN_EXISTING,
    FSOM_CREATE_ALWAYS,
    FSE_NOT_EXIST
};
extern char host_storage[512];
extern bool host_exists;
extern bool host_write_fail;
static inline bool storage_simply_mkdir(Storage* storage, const char* path) {
    (void)storage;
    (void)path;
    return true;
}
static inline bool storage_simply_remove_recursive(Storage* storage, const char* path) {
    (void)storage;
    (void)path;
    return true;
}
static inline File* storage_file_alloc(Storage* storage) {
    (void)storage;
    return calloc(1, sizeof(File));
}
static inline bool storage_file_open(File* file, const char* path, int access, int mode) {
    (void)path;
    (void)mode;
    if(access == FSAM_READ && !host_exists) {
        file->error = FSE_NOT_EXIST;
        return false;
    }
    if(access == FSAM_WRITE) {
        if(host_write_fail) return false;
        host_storage[0] = '\0';
        host_exists = true;
    }
    file->position = 0;
    return true;
}
static inline size_t storage_file_read(File* file, void* output, size_t size) {
    size_t remaining = strlen(host_storage) - file->position;
    if(size > remaining) size = remaining;
    memcpy(output, host_storage + file->position, size);
    file->position += size;
    return size;
}
static inline size_t storage_file_write(File* file, const void* input, size_t size) {
    if(host_write_fail || file->position + size >= sizeof(host_storage)) return 0;
    memcpy(host_storage + file->position, input, size);
    file->position += size;
    host_storage[file->position] = '\0';
    return size;
}
static inline int storage_file_get_error(File* file) {
    return file->error;
}
static inline void storage_file_close(File* file) {
    (void)file;
}
static inline void storage_file_free(File* file) {
    free(file);
}
