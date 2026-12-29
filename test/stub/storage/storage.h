// Just enough of the firmware for paxton_file.c, on top of plain files
#pragma once

#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXT_PATH(p)     "test/ext/" p
#define furi_check(x)   assert(x)
#define FURI_LOG_E(...) ((void)0)

typedef struct {
    bool full; // nothing more reaches the card, and only the close says so
} Storage;

typedef struct {
    char s[300];
} FuriString;

static inline FuriString* furi_string_alloc(void) {
    return calloc(1, sizeof(FuriString));
}
static inline FuriString* furi_string_alloc_printf(const char* format, ...) {
    FuriString* s = furi_string_alloc();
    va_list args;
    va_start(args, format);
    vsnprintf(s->s, sizeof(s->s), format, args);
    va_end(args);
    return s;
}
static inline bool furi_string_equal(FuriString* s, const char* text) {
    return !strcmp(s->s, text);
}
static inline const char* furi_string_get_cstr(FuriString* s) {
    return s->s;
}
static inline void furi_string_free(FuriString* s) {
    free(s);
}

static inline bool storage_common_exists(Storage* storage, const char* path) {
    (void)storage;
    FILE* f = fopen(path, "rb");
    if(f) fclose(f);
    return f;
}
static inline bool storage_simply_remove(Storage* storage, const char* path) {
    (void)storage;
    return remove(path) == 0;
}
static inline bool storage_simply_mkdir(Storage* storage, const char* path) {
    (void)storage;
#ifdef _WIN32
    return mkdir(path) == 0 || errno == EEXIST;
#else
    return mkdir(path, 0777) == 0 || errno == EEXIST;
#endif
}
