#pragma once

#include "layout.h"
#include "layout_rejection.h"
#include "layout_source.h"

typedef struct LayoutReaderPair LayoutReaderPair;

LayoutReaderPair* layout_reader_pair_alloc(void);

void layout_reader_pair_free(LayoutReaderPair* layout_reader_pair);

/* Answers as layout_reader_read does, but a layout lives until the read after the next layout's,
 * or the free. */
const Layout* layout_reader_pair_read(
    LayoutReaderPair* layout_reader_pair,
    LayoutSource* source,
    LayoutRejection* rejection);
