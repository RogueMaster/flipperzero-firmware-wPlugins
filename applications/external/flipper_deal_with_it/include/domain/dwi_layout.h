#pragma once

#include "include/domain/dwi_corpus.h"

#define DWI_LINES   3
#define DWI_LINE_PX 120

typedef uint8_t (*DwiGlyphWidth)(void* ctx, uint8_t latin1_char);

/* start and len are byte indexes into the Latin-1 string. */
typedef struct {
    uint8_t count;
    uint8_t start[DWI_LINES];
    uint8_t len[DWI_LINES];
} DwiLayout;

/* Breaks at single spaces; the space at a break belongs to neither line. A line may be exactly
 * DWI_LINE_PX wide. False when the text needs more than DWI_LINES lines or a word alone is
 * wider than a line. */
bool dwi_layout_wrap(const char* latin1, DwiGlyphWidth w, void* ctx, DwiLayout* out);

/* order holds 1-based piece numbers; pieces are joined by one space. Truncates safely. */
void dwi_compose(
    const char* const pieces[DWI_PIECES],
    const uint8_t order[DWI_PIECES],
    char* out,
    size_t cap);
