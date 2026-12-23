#pragma once

#include <stddef.h>

#include "../core/option.h"

typedef struct OptionsFile OptionsFile;

OptionsFile* options_file_alloc(void);

void options_file_free(OptionsFile* options_file);

/* A value the file does not hold, or a word not among its option's, gives the fallback. */
size_t options_file_read_option(OptionsFile* options_file, Option option, size_t fallback);

void options_file_set_option(OptionsFile* options_file, Option option, size_t value);

/* The name of the layout's file moved to last; empty for none. */
const char* options_file_read_layout(OptionsFile* options_file);

void options_file_set_layout(OptionsFile* options_file, const char* name);
