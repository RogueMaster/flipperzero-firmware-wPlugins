#pragma once

#include "layout.h"
#include "layout_rejection.h"
#include "layout_source.h"

typedef struct LayoutReader LayoutReader;

LayoutReader* layout_reader_alloc(void);

void layout_reader_free(LayoutReader* layout_reader);

/* NULL for a file rejected, which the rejection then tells of; with a layout, the rejection tells
 * of the first block not loaded, or of none. The layout lives until the next read or the free. */
const Layout* layout_reader_read(
    LayoutReader* layout_reader,
    LayoutSource* source,
    LayoutRejection* rejection);
