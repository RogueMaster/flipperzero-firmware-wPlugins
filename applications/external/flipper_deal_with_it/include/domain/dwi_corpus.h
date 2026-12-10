#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DWI_PIECES            3
#define DWI_MIN_PER_COLUMN    40
#define DWI_MAX_PER_COLUMN    96
#define DWI_PIECE_MAX         40
#define DWI_PREFIXES_MAX      96
#define DWI_INVARIANT_SECTION 2

typedef enum {
    DwiCorpusOk,
    DwiCorpusBadHeader,
    DwiCorpusMissingSection,
    DwiCorpusShortColumn,
    DwiCorpusTooMany,
    DwiCorpusBadText,
    DwiCorpusTooLong,
    DwiCorpusNotInvariant
} DwiCorpusStatus;

typedef struct {
    uint8_t order[DWI_PIECES];
    uint16_t count[DWI_PIECES];
    uint32_t offset[DWI_PIECES][DWI_MAX_PER_COLUMN];
} DwiCorpusIndex;

_Static_assert(
    sizeof(DwiCorpusIndex) <= 1200,
    "the index must stay small enough for the app stack");

typedef struct {
    DwiCorpusStatus status;
    uint32_t line;
} DwiCorpusResult;

/* Reads the next line (without '\n') into buf; false at EOF. A line longer than cap - 1 is
 * truncated to cap - 1 bytes and its remainder is discarded through the '\n'. */
typedef bool (*DwiLineReader)(void* ctx, char* buf, size_t cap, uint32_t* offset_out);
/* Reads the line that starts at offset; false on failure. */
typedef bool (*DwiLineAt)(void* ctx, uint32_t offset, char* buf, size_t cap);

typedef enum {
    DwiLineBlank,
    DwiLineComment,
    DwiLineOrder,
    DwiLinePrefixes,
    DwiLineSection,
    DwiLinePiece,
    DwiLineBad
} DwiLineKind;

/* For DwiLineSection, *section_out is the section number (1..3); for DwiLineOrder and
 * DwiLinePrefixes, *value_text_out points at the text after '='. Both may be NULL.
 * Trailing spaces and tabs on header and section lines are ignored. */
DwiLineKind
    dwi_corpus_classify_line(const char* line, uint8_t* section_out, const char** value_text_out);

bool dwi_corpus_parse_order(const char* value, uint8_t order_out[DWI_PIECES]);

/* Stores the comma-separated prefixes converted to Latin-1. */
bool dwi_corpus_parse_prefixes(const char* value, char out[DWI_PREFIXES_MAX]);

/* Validates a UTF-8 piece and writes it in Latin-1. prefixes_latin1 may be NULL; when set,
 * section 2 pieces must start with one of its entries followed by a space. */
DwiCorpusStatus dwi_corpus_check_piece(
    const char* utf8,
    uint8_t section,
    const char* prefixes_latin1,
    char latin1_out[DWI_PIECE_MAX + 1]);
