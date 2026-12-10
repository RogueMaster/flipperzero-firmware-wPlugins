#include "include/domain/dwi_corpus.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_parse_order(void) {
    uint8_t order[DWI_PIECES];
    assert(dwi_corpus_parse_order("2,1,3", order));
    assert(order[0] == 2 && order[1] == 1 && order[2] == 3);
    assert(!dwi_corpus_parse_order("1,1,3", order));
    assert(!dwi_corpus_parse_order("2,2,3", order));
    assert(!dwi_corpus_parse_order("1,3,3", order));
    assert(!dwi_corpus_parse_order("1,2", order));
    assert(!dwi_corpus_parse_order("1,2,4", order));
    assert(!dwi_corpus_parse_order("1,2,3,", order));
    assert(!dwi_corpus_parse_order("1;2;3", order));
}

static void test_parse_prefixes(void) {
    char out[DWI_PREFIXES_MAX];
    assert(dwi_corpus_parse_prefixes("de,m\xC3\xA1s", out));
    assert(strcmp(out, "de,m\xE1s") == 0);
    assert(!dwi_corpus_parse_prefixes("\xF0\x9F\x98\x8E", out));
    assert(!dwi_corpus_parse_prefixes("", out));
}

static void test_check_piece_rejects_blank_and_padded(void) {
    char out[DWI_PIECE_MAX + 1];
    assert(dwi_corpus_check_piece("", 1, NULL, out) == DwiCorpusBadText);
    assert(dwi_corpus_check_piece(" \t ", 1, NULL, out) == DwiCorpusBadText);
    assert(dwi_corpus_check_piece(" a", 1, NULL, out) == DwiCorpusBadText);
    assert(dwi_corpus_check_piece("a\t", 1, NULL, out) == DwiCorpusBadText);
    assert(dwi_corpus_check_piece("a b", 1, NULL, out) == DwiCorpusOk);
}

static void test_check_piece_length_limit(void) {
    char out[DWI_PIECE_MAX + 1];
    char text[DWI_PIECE_MAX + 2];
    memset(text, 'x', DWI_PIECE_MAX);
    text[DWI_PIECE_MAX] = '\0';
    assert(dwi_corpus_check_piece(text, 1, NULL, out) == DwiCorpusOk);
    text[DWI_PIECE_MAX] = 'x';
    text[DWI_PIECE_MAX + 1] = '\0';
    assert(dwi_corpus_check_piece(text, 1, NULL, out) == DwiCorpusTooLong);
}

int main(void) {
    test_parse_order();
    test_parse_prefixes();
    test_check_piece_rejects_blank_and_padded();
    test_check_piece_length_limit();
    puts("test_dwi_corpus: ok");
    return 0;
}
