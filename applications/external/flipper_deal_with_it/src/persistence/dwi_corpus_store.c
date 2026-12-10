#include "include/persistence/dwi_corpus_store.h"

#include <string.h>

#define LINE_CAP 160

typedef struct {
    DwiCorpusIndex* idx;
    uint32_t line;
    uint8_t section;
    bool have_order;
    bool have_prefixes;
    bool seen[DWI_PIECES];
    char prefixes[DWI_PREFIXES_MAX];
} Scan;

static DwiCorpusResult fail(DwiCorpusStatus status, uint32_t line) {
    DwiCorpusResult r = {status, line};
    return r;
}

static void strip_cr(char* line) {
    size_t n = strlen(line);
    if(n != 0 && line[n - 1] == '\r') {
        line[n - 1] = '\0';
    }
}

static DwiCorpusResult close_section(const Scan* s, uint32_t line) {
    if(s->section != 0 && s->idx->count[s->section - 1] < DWI_MIN_PER_COLUMN) {
        return fail(DwiCorpusShortColumn, line);
    }
    return fail(DwiCorpusOk, 0);
}

static DwiCorpusResult handle_header(Scan* s, DwiLineKind kind, const char* value) {
    if(s->section != 0) {
        return fail(DwiCorpusBadHeader, s->line);
    }
    if(kind == DwiLineOrder) {
        if(s->have_order || !dwi_corpus_parse_order(value, s->idx->order)) {
            return fail(DwiCorpusBadHeader, s->line);
        }
        s->have_order = true;
    } else {
        if(s->have_prefixes || !dwi_corpus_parse_prefixes(value, s->prefixes)) {
            return fail(DwiCorpusBadHeader, s->line);
        }
        s->have_prefixes = true;
    }
    return fail(DwiCorpusOk, 0);
}

static DwiCorpusResult handle_section(Scan* s, uint8_t number) {
    DwiCorpusResult r = close_section(s, s->line);
    if(r.status != DwiCorpusOk) {
        return r;
    }
    if(!s->have_order || s->seen[number - 1]) {
        return fail(DwiCorpusBadHeader, s->line);
    }
    s->seen[number - 1] = true;
    s->section = number;
    return fail(DwiCorpusOk, 0);
}

static DwiCorpusResult handle_piece(Scan* s, const char* text, uint32_t offset) {
    if(s->section == 0) {
        return fail(DwiCorpusBadHeader, s->line);
    }
    uint16_t* count = &s->idx->count[s->section - 1];
    if(*count >= DWI_MAX_PER_COLUMN) {
        return fail(DwiCorpusTooMany, s->line);
    }
    char latin1[DWI_PIECE_MAX + 1];
    DwiCorpusStatus st =
        dwi_corpus_check_piece(text, s->section, s->have_prefixes ? s->prefixes : NULL, latin1);
    if(st != DwiCorpusOk) {
        return fail(st, s->line);
    }
    s->idx->offset[s->section - 1][(*count)++] = offset;
    return fail(DwiCorpusOk, 0);
}

static DwiCorpusResult handle_line(Scan* s, const char* line, uint32_t offset) {
    // Only read for section lines, where the classifier has set it.
    // mull-ignore-next: cxx_init_const
    uint8_t number = 0;
    const char* value = NULL;
    DwiLineKind kind = dwi_corpus_classify_line(line, &number, &value);
    switch(kind) {
    case DwiLineBlank:
    case DwiLineComment:
        return fail(DwiCorpusOk, 0);
    case DwiLineOrder:
    case DwiLinePrefixes:
        return handle_header(s, kind, value);
    case DwiLineSection:
        return handle_section(s, number);
    case DwiLinePiece:
        return handle_piece(s, line, offset);
    default:
        return fail(DwiCorpusBadHeader, s->line);
    }
}

DwiCorpusResult dwi_corpus_index(DwiLineReader read, void* ctx, DwiCorpusIndex* out) {
    memset(out, 0, sizeof(*out));
    Scan s = {.idx = out};
    char line[LINE_CAP];
    // The reader sets it for every line it returns.
    // mull-ignore-next: cxx_init_const
    uint32_t offset = 0;
    while(read(ctx, line, sizeof(line), &offset)) {
        s.line++;
        if(strlen(line) == sizeof(line) - 1) {
            return fail(DwiCorpusTooLong, s.line);
        }
        if(s.line == 1 && strncmp(line, "\xEF\xBB\xBF", 3) == 0) {
            memmove(line, line + 3, strlen(line + 3) + 1);
        }
        strip_cr(line);
        DwiCorpusResult r = handle_line(&s, line, offset);
        if(r.status != DwiCorpusOk) {
            return r;
        }
    }
    if(!s.have_order) {
        return fail(DwiCorpusBadHeader, s.line + 1);
    }
    for(int c = 0; c < DWI_PIECES; c++) {
        if(!s.seen[c]) {
            return fail(DwiCorpusMissingSection, s.line + 1);
        }
    }
    DwiCorpusResult r = close_section(&s, s.line + 1);
    if(r.status != DwiCorpusOk) {
        return r;
    }
    return fail(DwiCorpusOk, 0);
}

bool dwi_corpus_piece(
    const DwiCorpusIndex* idx,
    DwiLineAt at,
    void* ctx,
    uint8_t column,
    uint16_t i,
    char* latin1_out,
    size_t cap) {
    if(column >= DWI_PIECES || i >= idx->count[column]) {
        return false;
    }
    char line[LINE_CAP];
    if(!at(ctx, idx->offset[column][i], line, sizeof(line))) {
        return false;
    }
    strip_cr(line);
    char latin1[DWI_PIECE_MAX + 1];
    // Without prefixes the section number is not consulted.
    // mull-ignore-next: cxx_add_to_sub
    if(dwi_corpus_check_piece(line, (uint8_t)(column + 1), NULL, latin1) != DwiCorpusOk) {
        return false;
    }
    if(strlen(latin1) + 1 > cap) {
        return false;
    }
    memcpy(latin1_out, latin1, strlen(latin1) + 1);
    return true;
}
