#include "include/domain/dwi_corpus.h"

#include "include/domain/dwi_text.h"

#include <string.h>

#define LINE_BUF_MAX 160

DwiLineKind
    dwi_corpus_classify_line(const char* line, uint8_t* section_out, const char** value_text_out) {
    if(line[0] == '\0') {
        return DwiLineBlank;
    }
    if(line[0] == '#') {
        return DwiLineComment;
    }
    if(strncmp(line, "order=", 6) == 0) {
        if(value_text_out != NULL) {
            *value_text_out = line + 6;
        }
        return DwiLineOrder;
    }
    if(strncmp(line, "invariant_prefixes=", 19) == 0) {
        if(value_text_out != NULL) {
            *value_text_out = line + 19;
        }
        return DwiLinePrefixes;
    }
    if(line[0] == '[') {
        if(line[1] >= '1' && line[1] <= '0' + DWI_PIECES && line[2] == ']' &&
           line[3 + strspn(line + 3, " \t")] == '\0') {
            if(section_out != NULL) {
                *section_out = (uint8_t)(line[1] - '0');
            }
            return DwiLineSection;
        }
        return DwiLineBad;
    }
    return DwiLinePiece;
}

static size_t trimmed_len(const char* s) {
    size_t n = strlen(s);
    while(n != 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) {
        n--;
    }
    return n;
}

bool dwi_corpus_parse_order(const char* value, uint8_t order_out[DWI_PIECES]) {
    if(trimmed_len(value) != 2 * DWI_PIECES - 1) {
        return false;
    }
    uint8_t seen = 0;
    for(int i = 0; i < DWI_PIECES; i++) {
        char c = value[2 * i];
        if(c < '1' || c > '0' + DWI_PIECES) {
            return false;
        }
        uint8_t digit = (uint8_t)(c - '0');
        // Only has to be distinct per digit: shifting by digit + 1 marks the same set.
        // mull-ignore-next: cxx_sub_to_add
        uint8_t bit = (uint8_t)(1u << (digit - 1));
        if((seen & bit) != 0) {
            return false;
        }
        if(i < DWI_PIECES - 1 && value[2 * i + 1] != ',') {
            return false;
        }
        seen |= bit;
        order_out[i] = digit;
    }
    return true;
}

bool dwi_corpus_parse_prefixes(const char* value, char out[DWI_PREFIXES_MAX]) {
    char trimmed[DWI_PREFIXES_MAX * 2];
    size_t n = trimmed_len(value);
    // Only the one-byte overrun of trimmed differs at n == sizeof(trimmed); the conversion
    // below rejects every length from DWI_PREFIXES_MAX up either way.
    // mull-ignore-next: cxx_ge_to_gt
    if(n == 0 || n >= sizeof(trimmed)) {
        return false;
    }
    memcpy(trimmed, value, n);
    trimmed[n] = '\0';
    return dwi_utf8_to_latin1(trimmed, out, DWI_PREFIXES_MAX);
}

static bool starts_with_invariant(const char* piece, const char* prefixes) {
    const char* p = prefixes;
    while(*p != '\0') {
        size_t len = strcspn(p, ",");
        if(len != 0 && strncmp(piece, p, len) == 0 && piece[len] == ' ') {
            return true;
        }
        p += len;
        if(*p == ',') {
            p++;
        }
    }
    return false;
}

DwiCorpusStatus dwi_corpus_check_piece(
    const char* utf8,
    uint8_t section,
    const char* prefixes_latin1,
    char latin1_out[DWI_PIECE_MAX + 1]) {
    char tmp[LINE_BUF_MAX];
    if(!dwi_utf8_to_latin1(utf8, tmp, sizeof(tmp))) {
        return DwiCorpusBadText;
    }
    size_t len = strlen(tmp);
    if(trimmed_len(tmp) == 0 || tmp[0] == ' ' || tmp[0] == '\t' || trimmed_len(tmp) != len) {
        return DwiCorpusBadText;
    }
    if(dwi_latin1_len(tmp) > DWI_PIECE_MAX) {
        return DwiCorpusTooLong;
    }
    if(section == DWI_INVARIANT_SECTION && prefixes_latin1 != NULL &&
       !starts_with_invariant(tmp, prefixes_latin1)) {
        return DwiCorpusNotInvariant;
    }
    memcpy(latin1_out, tmp, len + 1);
    return DwiCorpusOk;
}
