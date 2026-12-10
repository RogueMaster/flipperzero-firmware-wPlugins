#pragma once

#include "include/domain/dwi_progress.h"

#include <stdbool.h>
#include <stddef.h>

#define DWI_SETTINGS_VERSION 1

typedef enum {
    DwiLangEn,
    DwiLangEs
} DwiLang;

typedef struct {
    DwiLang lang;
    DwiSource source;
} DwiSettings;

void dwi_settings_default(DwiSettings* s);

/* Bytes written excluding the NUL, or 0 when cap is too small. */
size_t dwi_settings_write(const DwiSettings* s, char* buf, size_t cap);

/* False when the text is not valid version 1; *out then holds the defaults. */
bool dwi_settings_parse(const char* buf, DwiSettings* out);
