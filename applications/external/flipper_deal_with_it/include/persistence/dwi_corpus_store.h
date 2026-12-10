#pragma once

#include "include/domain/dwi_corpus.h"

DwiCorpusResult dwi_corpus_index(DwiLineReader read, void* ctx, DwiCorpusIndex* out);

/* column is 0-based (section [1] is column 0); the result is NUL-terminated Latin-1. */
bool dwi_corpus_piece(
    const DwiCorpusIndex* idx,
    DwiLineAt at,
    void* ctx,
    uint8_t column,
    uint16_t i,
    char* latin1_out,
    size_t cap);
