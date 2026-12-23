#pragma once

#include <stddef.h>

typedef enum {
    LayoutSourceReadValue,
    LayoutSourceReadOther,
    LayoutSourceReadEnd,
} LayoutSourceRead;

typedef struct LayoutSource LayoutSource;

size_t layout_source_size(const LayoutSource* source);

/* The line of the field the last read stopped at, from 1; 0 before a read and at the end. */
size_t layout_source_line(const LayoutSource* source);

/* Takes the next field where its key is `key` and leaves it otherwise. The value lives until the
 * next read. */
LayoutSourceRead layout_source_read(LayoutSource* source, const char* key, const char** value);
