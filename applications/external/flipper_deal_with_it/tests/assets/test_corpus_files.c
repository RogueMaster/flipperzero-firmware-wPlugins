#include "include/domain/dwi_layout.h"
#include "include/persistence/dwi_corpus_store.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool file_read(void* ctx, char* buf, size_t cap, uint32_t* offset_out) {
    FILE* f = ctx;
    long pos = ftell(f);
    int c = fgetc(f);
    if(c == EOF || pos < 0) {
        return false;
    }
    *offset_out = (uint32_t)pos;
    size_t n = 0;
    while(c != EOF && c != '\n') {
        if(n + 1 < cap) {
            buf[n++] = (char)c;
        }
        c = fgetc(f);
    }
    buf[n] = '\0';
    return true;
}

static bool file_line_at(void* ctx, uint32_t offset, char* buf, size_t cap) {
    FILE* f = ctx;
    if(fseek(f, (long)offset, SEEK_SET) != 0 || fgets(buf, (int)cap, f) == NULL) {
        return false;
    }
    buf[strcspn(buf, "\n")] = '\0';
    return true;
}

static uint8_t fixed_width(void* ctx, uint8_t c) {
    (void)ctx;
    (void)c;
    return 6;
}

static void check_corpus(const char* path, const uint8_t expected_order[DWI_PIECES]) {
    FILE* f = fopen(path, "rb");
    if(f == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
    }
    assert(f != NULL);
    DwiCorpusIndex idx;
    DwiCorpusResult r = dwi_corpus_index(file_read, f, &idx);
    fclose(f);
    if(r.status != DwiCorpusOk) {
        fprintf(stderr, "%s: status %d at line %u\n", path, (int)r.status, (unsigned)r.line);
    }
    assert(r.status == DwiCorpusOk);
    for(int i = 0; i < DWI_PIECES; i++) {
        assert(idx.count[i] >= DWI_MIN_PER_COLUMN);
        assert(idx.order[i] == expected_order[i]);
    }
}

static bool declares_prefixes_before_section_2(const char* path) {
    FILE* f = fopen(path, "rb");
    assert(f != NULL);
    char line[256];
    bool found = false;
    while(fgets(line, sizeof(line), f) != NULL) {
        if(strncmp(line, "[2]", 3) == 0) {
            break;
        }
        if(strncmp(line, "invariant_prefixes=", 19) == 0) {
            found = true;
        }
    }
    fclose(f);
    return found;
}

static void test_shipped_corpora_valid(void) {
    assert(declares_prefixes_before_section_2("assets/es.txt"));
    assert(!declares_prefixes_before_section_2("assets/en.txt"));
    const uint8_t en_order[DWI_PIECES] = {2, 1, 3};
    const uint8_t es_order[DWI_PIECES] = {1, 2, 3};
    check_corpus("assets/en.txt", en_order);
    check_corpus("assets/es.txt", es_order);
}

static char pieces[DWI_PIECES][DWI_MAX_PER_COLUMN][DWI_PIECE_MAX + 1];

static unsigned check_every_combination(const char* path) {
    FILE* f = fopen(path, "rb");
    assert(f != NULL);
    DwiCorpusIndex idx;
    DwiCorpusResult r = dwi_corpus_index(file_read, f, &idx);
    assert(r.status == DwiCorpusOk);
    for(uint8_t c = 0; c < DWI_PIECES; c++) {
        for(uint16_t i = 0; i < idx.count[c]; i++) {
            assert(dwi_corpus_piece(&idx, file_line_at, f, c, i, pieces[c][i], DWI_PIECE_MAX + 1));
        }
    }
    fclose(f);
    unsigned failures = 0;
    for(uint16_t a = 0; a < idx.count[0]; a++) {
        for(uint16_t b = 0; b < idx.count[1]; b++) {
            for(uint16_t d = 0; d < idx.count[2]; d++) {
                const char* p[DWI_PIECES] = {pieces[0][a], pieces[1][b], pieces[2][d]};
                char text[3 * DWI_PIECE_MAX + 3];
                dwi_compose(p, idx.order, text, sizeof(text));
                DwiLayout layout;
                if(!dwi_layout_wrap(text, fixed_width, NULL, &layout)) {
                    fprintf(stderr, "%s does not fit: [%s] [%s] [%s]\n", path, p[0], p[1], p[2]);
                    failures++;
                }
            }
        }
    }
    return failures;
}

static void test_every_combination_fits(void) {
    unsigned failures = check_every_combination("assets/en.txt");
    failures += check_every_combination("assets/es.txt");
    assert(failures == 0);
}

int main(void) {
    test_shipped_corpora_valid();
    test_every_combination_fits();
    puts("test_corpus_files: ok");
    return 0;
}
