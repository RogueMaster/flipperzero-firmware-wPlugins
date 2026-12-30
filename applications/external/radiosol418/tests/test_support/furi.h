#pragma once
#include <stdio.h>
#include <stdlib.h>
#define RECORD_STORAGE "storage"
#define FURI_LOG_E(tag, ...)          \
    do {                              \
        fprintf(stderr, "%s: ", tag); \
        fprintf(stderr, __VA_ARGS__); \
        fputc('\n', stderr);          \
    } while(0)
static inline void* furi_record_open(const char* name) {
    (void)name;
    return NULL;
}
static inline void furi_record_close(const char* name) {
    (void)name;
}
