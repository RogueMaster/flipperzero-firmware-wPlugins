#include <string.h>

#include "layout_reader_pair.h"
#include "layout_source_fake.h"
#include "test.h"

static const Layout*
    layout_reader_pair_test_read(LayoutReaderPair* layout_reader_pair, const char* name) {
    const LayoutSourceFakeField fields[] = {
        {"Filetype", "Claude Remote Layout"},
        {"Version", "1"},
        {"Name", name},
    };
    LayoutSource* source = layout_source_fake_alloc(fields, test_count(fields));
    LayoutRejection rejection;
    const Layout* layout = layout_reader_pair_read(layout_reader_pair, source, &rejection);
    layout_source_fake_free(source);

    return layout;
}

/* The mistake stands last, so the reader has written the name over its layout before it. */
static void assert_rejects(LayoutReaderPair* layout_reader_pair) {
    const LayoutSourceFakeField fields[] = {
        {"Filetype", "Claude Remote Layout"},
        {"Version", "1"},
        {"Name", "rejected"},
        {"color", "black"},
    };
    LayoutSource* source = layout_source_fake_alloc(fields, test_count(fields));
    LayoutRejection rejection;
    assert(layout_reader_pair_read(layout_reader_pair, source, &rejection) == NULL);
    assert(rejection.reason == LayoutRejectionReasonField);
    assert(rejection.line == 4);
    layout_source_fake_free(source);
}

static void test_a_layout_past_the_next(void) {
    LayoutReaderPair* layout_reader_pair = layout_reader_pair_alloc();
    const Layout* first = layout_reader_pair_test_read(layout_reader_pair, "first");
    const Layout* second = layout_reader_pair_test_read(layout_reader_pair, "second");
    assert(strcmp(first->name, "first") == 0);
    assert(strcmp(second->name, "second") == 0);

    const Layout* third = layout_reader_pair_test_read(layout_reader_pair, "third");
    assert(strcmp(second->name, "second") == 0);
    assert(strcmp(third->name, "third") == 0);
    layout_reader_pair_free(layout_reader_pair);
}

static void test_a_layout_past_the_rejected(void) {
    LayoutReaderPair* layout_reader_pair = layout_reader_pair_alloc();
    const Layout* layout = layout_reader_pair_test_read(layout_reader_pair, "first");
    assert_rejects(layout_reader_pair);
    assert_rejects(layout_reader_pair);
    assert(strcmp(layout->name, "first") == 0);
    layout_reader_pair_free(layout_reader_pair);
}

int main(void) {
    test_run(test_a_layout_past_the_next);
    test_run(test_a_layout_past_the_rejected);

    return 0;
}
