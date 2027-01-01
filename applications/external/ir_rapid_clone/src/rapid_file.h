#pragma once

#include "rapid_batch.h"
#include <storage/storage.h>

#define RAPID_NAME_SIZE 22

typedef enum {
    RapidFileSaved,
    RapidFileExists,
    RapidFileError,
} RapidFileResult;

void rapid_file_suggest(Storage* storage, const RapidPreset* preset, char name[RAPID_NAME_SIZE]);
bool rapid_file_valid_name(const char* name);
RapidFileResult rapid_file_save(Storage* storage, const RapidBatch* batch, const char* name);
