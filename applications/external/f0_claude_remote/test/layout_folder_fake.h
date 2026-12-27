#pragma once

#include <stddef.h>

#include "layout_folder.h"
#include "layout_rejection.h"

/* The rejection is handed for every file, as the reader writes it for a layout too. */
typedef struct {
    const char* name;
    const Layout* layout;
    LayoutRejection rejection;
} LayoutFolderFakeFile;

LayoutFolder* layout_folder_fake_alloc(const LayoutFolderFakeFile* files, size_t count);

void layout_folder_fake_free(LayoutFolder* layout_folder);

size_t layout_folder_fake_read_count(const LayoutFolder* layout_folder);

const char* layout_folder_fake_read_name(const LayoutFolder* layout_folder, size_t index);
