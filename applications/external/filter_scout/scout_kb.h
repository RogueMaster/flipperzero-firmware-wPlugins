#pragma once

// What the app knows about filters and tags. Pure C, like scout_rules.

#include "scout_rules.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char* chip; /**< Short name for the scan screen chips. */
    const char* name;
    const char* text; /**< What the reader does and who fails it. */
} ScoutFilterInfo;

typedef struct {
    const char* name;
    const char* origin; /**< Market it is sold in, "" when not shown. */
    uint32_t passes; /**< SCOUT_FILTER_BIT flags of the filters it passes. */
} ScoutBlank;

extern const ScoutFilterInfo scout_kb_filters[ScoutFilterCount];

/** Ordered with the fewest passes first, so the plainest tag that fits comes first. */
extern const ScoutBlank scout_kb_blanks[];
extern const size_t scout_kb_blanks_count;

extern const char* const scout_kb_other_text;
extern const char* const scout_kb_tags_text;
extern const char* const scout_kb_about_text;

/** @return whether the blank passes every filter in found. */
bool scout_kb_blank_fits(const ScoutBlank* blank, uint32_t found);

#ifdef __cplusplus
}
#endif
