#include "layout_reader_pair.h"

#include <stdlib.h>

#include "layout_reader.h"

struct LayoutReaderPair {
    /* A read goes into the spare, so the layout in use stands while the next is tried. */
    LayoutReader* kept;
    LayoutReader* spare;
};

LayoutReaderPair* layout_reader_pair_alloc(void) {
    LayoutReaderPair* layout_reader_pair = malloc(sizeof(LayoutReaderPair));
    layout_reader_pair->kept = layout_reader_alloc();
    layout_reader_pair->spare = layout_reader_alloc();

    return layout_reader_pair;
}

void layout_reader_pair_free(LayoutReaderPair* layout_reader_pair) {
    layout_reader_free(layout_reader_pair->spare);
    layout_reader_free(layout_reader_pair->kept);
    free(layout_reader_pair);
}

const Layout* layout_reader_pair_read(
    LayoutReaderPair* layout_reader_pair,
    LayoutSource* source,
    LayoutRejection* rejection) {
    const Layout* layout = layout_reader_read(layout_reader_pair->spare, source, rejection);

    if(layout != NULL) {
        LayoutReader* kept = layout_reader_pair->kept;

        layout_reader_pair->kept = layout_reader_pair->spare;
        layout_reader_pair->spare = kept;
    }

    return layout;
}
