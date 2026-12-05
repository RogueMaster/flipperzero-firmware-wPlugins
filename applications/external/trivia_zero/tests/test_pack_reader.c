#define _DEFAULT_SOURCE
#include "include/infrastructure/pack_reader.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <sys/mman.h>
#include <unistd.h>

static bool parse_with_lengths(size_t q_len, size_t a_len) {
    char line[QUESTION_MAX + ANSWER_MAX + 16u];
    size_t n = (size_t)sprintf(line, "1\t2\t");
    memset(line + n, 'q', q_len);
    n += q_len;
    line[n++] = '\t';
    memset(line + n, 'a', a_len);
    n += a_len;
    Question q;
    return pack_parse_tsv_line(line, n, &q);
}

int main(void) {
    Question q;
    const char* line = "0\t6\tWhat year was Pelé born?\t1940";
    assert(pack_parse_tsv_line(line, strlen(line), &q) == true);
    assert(q.id == 0u);
    assert(q.category_id == 6u);
    assert(strcmp(q.question, "What year was Pelé born?") == 0);
    assert(strcmp(q.answer, "1940") == 0);

    const char* line_nl = "12\t1\tCapital of Spain?\tMadrid\n";
    assert(pack_parse_tsv_line(line_nl, strlen(line_nl), &q) == true);
    assert(q.id == 12u && q.category_id == 1u);
    assert(strcmp(q.question, "Capital of Spain?") == 0);
    assert(strcmp(q.answer, "Madrid") == 0);

    const char* bad = "1\t2\tonly three";
    assert(pack_parse_tsv_line(bad, strlen(bad), &q) == false);

    const char* bad_id = "abc\t2\tQ\tA";
    assert(pack_parse_tsv_line(bad_id, strlen(bad_id), &q) == false);

    const char* bad_cat = "1\t99\tQ\tA";
    assert(pack_parse_tsv_line(bad_cat, strlen(bad_cat), &q) == false);

    const char* line_cr = "3\t2\tQ\tA\r";
    assert(pack_parse_tsv_line(line_cr, strlen(line_cr), &q) == true);
    assert(strcmp(q.answer, "A") == 0);

    /* Lines placed flush against an unmapped page: reading past len, or before the
     * first byte once the end-of-line trimming has emptied the line, would fault. */
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    char* region =
        mmap(NULL, 2u * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(region != MAP_FAILED);
    assert(mprotect(region + page, page, PROT_NONE) == 0);
    memset(region, 'x', page);
    char* edge = region + page;
    edge[-2] = '\n';
    edge[-1] = '\n';
    assert(pack_parse_tsv_line(edge - 1, 1u, &q) == false);
    const char* two_tabs = "1\t2\tQ";
    memcpy(edge - 5, two_tabs, 5u);
    assert(pack_parse_tsv_line(edge - 5, 5u, &q) == false);
    assert(munmap(region, 2u * page) == 0);

    const char* extra_tab = "4\t2\tQ\tA\tB";
    assert(pack_parse_tsv_line(extra_tab, strlen(extra_tab), &q) == true);
    assert(strcmp(q.answer, "A\tB") == 0);

    const char* no_id = "\t1\t2\tQ\tA";
    assert(pack_parse_tsv_line(no_id, strlen(no_id), &q) == false);

    const char* long_id = "1234567890123456\t2\tQ\tA";
    assert(pack_parse_tsv_line(long_id, strlen(long_id), &q) == false);

    const char* long_cat = "1\t00000002\tQ\tA";
    assert(pack_parse_tsv_line(long_cat, strlen(long_cat), &q) == false);

    assert(parse_with_lengths(QUESTION_MAX - 1u, 1u) == true);
    assert(parse_with_lengths(QUESTION_MAX, 1u) == false);
    assert(parse_with_lengths(1u, ANSWER_MAX - 1u) == true);
    assert(parse_with_lengths(1u, ANSWER_MAX) == false);

    const uint8_t header_ok[] = {
        'T',
        'R',
        'V',
        'I',
        0x01,
        0x00,
        0x03,
        0x00,
        0x00,
        0x00,
    };
    PackIdxHeader h;
    assert(pack_idx_header_decode(header_ok, sizeof(header_ok), &h) == true);
    assert(h.version == 1u);
    assert(h.count == 3u);

    uint8_t bad_magic[sizeof(header_ok)];
    memcpy(bad_magic, header_ok, sizeof(header_ok));
    bad_magic[0] = 'X';
    assert(pack_idx_header_decode(bad_magic, sizeof(bad_magic), &h) == false);

    assert(pack_idx_header_decode(header_ok, 6u, &h) == false);

    const uint8_t header_wide[] = {
        'T',
        'R',
        'V',
        'I',
        0x34,
        0x12,
        0x78,
        0x56,
        0x34,
        0x12,
    };
    assert(pack_idx_header_decode(header_wide, sizeof(header_wide), &h) == true);
    assert(h.version == 0x1234u);
    assert(h.count == 0x12345678u);

    const uint8_t idx_blob[] = {
        'T',  'R',  'V',  'I',  0x01, 0x00, 0x03, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0xA0, 0x00, 0x00, 0x00,
    };
    uint32_t off;
    assert(pack_idx_offset_at(idx_blob, sizeof(idx_blob), 3u, 0u, &off) && off == 16u);
    assert(pack_idx_offset_at(idx_blob, sizeof(idx_blob), 3u, 2u, &off) && off == 160u);
    assert(pack_idx_offset_at(idx_blob, sizeof(idx_blob), 3u, 3u, &off) == false);

    assert(pack_idx_offset_at(idx_blob, sizeof(idx_blob) - 1u, 3u, 0u, &off) == false);

    /* Embedded-pack runtime, against the host stub (nine questions per language). */
    assert(pack_get_by_id(0u, &q) == false);
    assert(pack_open(LangEs) == true);
    assert(pack_count() == 9u);
    assert(pack_get_by_id(0u, NULL) == false);
    assert(pack_get_by_id(0u, &q) == true);
    assert(q.id == 0u && q.category_id == 1u);
    assert(strcmp(q.question, "¿Capital de España?") == 0);
    assert(strcmp(q.answer, "Madrid") == 0);
    assert(pack_get_by_id(8u, &q) == true);
    assert(q.id == 8u && strcmp(q.answer, "Picasso") == 0);
    assert(pack_get_by_id(9u, &q) == false);

    assert(pack_open(LangEn) == true);
    assert(pack_count() == 9u);
    assert(pack_get_by_id(0u, &q) == true);
    assert(strcmp(q.question, "Capital of Spain?") == 0);
    assert(pack_get_by_id(8u, &q) == true);
    assert(strcmp(q.answer, "Picasso") == 0);
    pack_close();
    assert(pack_count() == 0u);
    assert(pack_get_by_id(0u, &q) == false);

    return 0;
}
