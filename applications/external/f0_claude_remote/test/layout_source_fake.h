#pragma once

#include <stddef.h>

#include "layout_source.h"

typedef struct {
    const char* key;
    const char* value;
} LayoutSourceFakeField;

LayoutSource* layout_source_fake_alloc(const LayoutSourceFakeField* fields, size_t count);

void layout_source_fake_free(LayoutSource* source);

void layout_source_fake_set_size(LayoutSource* source, size_t size);
