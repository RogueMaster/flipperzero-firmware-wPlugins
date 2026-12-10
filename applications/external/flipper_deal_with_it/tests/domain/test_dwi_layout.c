#include "include/domain/dwi_layout.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

// cppcheck-suppress constParameterCallback
static uint8_t width_from_ctx(void* ctx, uint8_t c) {
    (void)c;
    return *(const uint8_t*)ctx;
}

static void test_wraps_at_word_boundary(void) {
    uint8_t px = 17; /* 7 characters per line */
    DwiLayout l;
    assert(dwi_layout_wrap("aaaa bbbb", width_from_ctx, &px, &l));
    assert(l.count == 2);
    assert(l.start[0] == 0 && l.len[0] == 4);
    assert(l.start[1] == 5 && l.len[1] == 4);
}

static void test_words_join_a_line_that_does_not_start_at_zero(void) {
    uint8_t px = 17; /* 7 characters per line */
    DwiLayout l;
    assert(dwi_layout_wrap("aaaaaaa bb cc", width_from_ctx, &px, &l));
    assert(l.count == 2);
    assert(l.start[1] == 8 && l.len[1] == 5);
}

static void test_too_many_lines_fails(void) {
    uint8_t px = 60; /* 2 characters per line */
    DwiLayout l;
    assert(dwi_layout_wrap("ab cd ef", width_from_ctx, &px, &l));
    assert(l.count == 3);
    assert(!dwi_layout_wrap("ab cd ef gh", width_from_ctx, &px, &l));
}

static void test_compose_respects_order(void) {
    const char* pieces[DWI_PIECES] = {"turnip", "absolute", "\xBF?"};
    const uint8_t order[DWI_PIECES] = {2, 1, 3};
    char out[64];
    dwi_compose(pieces, order, out, sizeof(out));
    assert(strcmp(out, "absolute turnip \xBF?") == 0);
}

static void test_compose_truncates_safely(void) {
    const char* pieces[DWI_PIECES] = {"one", "two", "three"};
    const uint8_t order[DWI_PIECES] = {1, 2, 3};
    char out[8];
    dwi_compose(pieces, order, out, sizeof(out));
    assert(strcmp(out, "one two") == 0);
    char tiny[1] = {'x'};
    dwi_compose(pieces, order, tiny, sizeof(tiny));
    assert(tiny[0] == '\0');
}

int main(void) {
    test_wraps_at_word_boundary();
    test_words_join_a_line_that_does_not_start_at_zero();
    test_too_many_lines_fails();
    test_compose_respects_order();
    test_compose_truncates_safely();
    puts("test_dwi_layout: ok");
    return 0;
}
