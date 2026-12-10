#pragma once

#include "include/domain/dwi_corpus.h"
#include "include/persistence/dwi_settings.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct DwiStorage DwiStorage;

/* Opens assets/es.txt or assets/en.txt; NULL when the file cannot be opened. */
DwiStorage* dwi_storage_open_corpus(DwiLang lang);

/* NULL-safe. */
void dwi_storage_close(DwiStorage* s);

/* DwiLineReader over the opened corpus: rewinds on open and reads sequentially. */
bool dwi_storage_read_line(void* ctx, char* buf, size_t cap, uint32_t* offset_out);

/* DwiLineAt over the opened corpus. */
bool dwi_storage_line_at(void* ctx, uint32_t offset, char* buf, size_t cap);

/* False when the file is missing or invalid; *out then holds the defaults. */
bool dwi_storage_load_settings(DwiSettings* out);

bool dwi_storage_save_settings(const DwiSettings* s);
