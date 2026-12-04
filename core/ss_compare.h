#pragma once

#include <stddef.h>

#include "ss_profiles.h"

typedef struct {
    bool same_protocol; /* same name and same length, so bits line up */
    uint64_t diff_mask; /* changed bits of the display key */
    uint8_t changed_bits;
    uint16_t changed_groups; /* bit n set: profile group n changed */
} SsComparison;

SsComparison ss_compare(const SsCapture* marked, const SsCapture* latest);

/* One sentence for the Compare page, wrapped for the screen. Always terminated. */
void ss_compare_sentence(
    const SsComparison* comparison,
    const SsCapture* latest,
    char* out,
    size_t out_size);
