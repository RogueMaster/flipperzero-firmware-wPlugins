#pragma once

#include <stddef.h>

#include "irs_profiles.h"

/* The marked capture against the latest one. */
typedef struct {
    bool same_protocol; /* same name, so fields and bits line up */
    bool is_decoded; /* both were decoded by the firmware */
    bool address_changed;
    bool command_changed;
    uint16_t changed_groups; /* bit n set: profile group n differs on the wire */
    bool same_length; /* unrecognized: same bit count, so bits line up */
    uint16_t changed_bits; /* unrecognized: bits that differ */
    uint16_t compared_bits;
} IrsComparison;

void irs_compare(const IrsCapture* marked, const IrsCapture* latest, IrsComparison* comparison);

/* One sentence for the Compare layer, wrapped for the screen. Always terminated. */
void irs_compare_sentence(const IrsComparison* comparison, char* out, size_t out_size);
