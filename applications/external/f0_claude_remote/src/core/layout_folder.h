#pragma once

#include "layout.h"
#include "layout_folder_name.h"
#include "layout_rejection.h"

typedef struct LayoutFolder LayoutFolder;

void layout_folder_open(LayoutFolder* layout_folder);

void layout_folder_close(LayoutFolder* layout_folder);

/* A file's name, which lives until the next call; NULL after the last file. */
const char* layout_folder_next(LayoutFolder* layout_folder);

/* NULL for a file rejected, which the rejection then tells of; with a layout, the rejection tells
 * of the first block not loaded, or of none. A layout lives until the read after the next
 * layout's. */
const Layout*
    layout_folder_read(LayoutFolder* layout_folder, const char* name, LayoutRejection* rejection);
