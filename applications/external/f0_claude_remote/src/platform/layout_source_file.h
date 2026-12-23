#pragma once

#include <storage/storage.h>

#include "../core/layout_source.h"

LayoutSource* layout_source_file_alloc(Storage* storage, const char* path);

void layout_source_file_free(LayoutSource* source);
