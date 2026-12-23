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
    /** What Test tag sends for it; NULL for SCOUT_FILTERS_DATA, which it can't run. */
    const char* test_text;
} ScoutFilterInfo;

typedef struct {
    const char* name; /**< Folder in the guide, row in Scan reader and Test tag. */
    const char* tags_text; /**< The guide's "Which tag?" page. */
    /** What a "*" on a tag means, e.g. a filter only some batches fail. NULL if none of its
     *  tags is starred. 3 lines at most after the page's "* ", to stay on its first screen. */
    const char* unsure_text;
} ScoutReaderInfo;

typedef struct {
    const char* name; /**< Short: its row in Tags and its page's title. */
    /** International name, NULL if none: its page shows "name (alias)" in place of origin. */
    const char* alias;
    const char* origin; /**< Market it is sold in, "" when not shown. */
    uint8_t reader; /**< ScoutReader: Tags lists it only for this reader's scans. */
    uint32_t passes; /**< SCOUT_FILTER_BIT flags of the filters it passes. */
    bool unsure; /**< Some batches may fail a filter it counts as passing: listed with "*". */
} ScoutBlank;

/** Most tags one reader may have: Tags shows every one in a row. */
#define SCOUT_KB_TAGS_MAX (8U)

extern const ScoutReaderInfo scout_kb_readers[ScoutReaderCount];
extern const ScoutFilterInfo scout_kb_filters[ScoutFilterCount];

/** Grouped by reader, each with the fewest passes first, so the plainest tag that fits comes
 *  first. */
extern const ScoutBlank scout_kb_blanks[];
extern const size_t scout_kb_blanks_count;

extern const char* const scout_kb_other_text;
extern const char* const scout_kb_like_text;
extern const char* const scout_kb_uid_text;
extern const char* const scout_kb_about_text;

/** @return whether the blank is for this reader and passes every filter in found. */
bool scout_kb_blank_fits(const ScoutBlank* blank, ScoutReader reader, uint32_t found);

/** Appends the chips of filters to out, a space apart, each one in marked with "?". Spaces, as
 *  a "+" is 3 times as wide: Iron Logic's four chips take 89 of 128 px, and TP never joins
 *  them. */
void scout_kb_chips_cat(char* out, size_t size, uint32_t filters, uint32_t marked);

/** @return the index in scout_kb_blanks of the nth blank (from 0) that fits, as Tags lists
 *  them, or scout_kb_blanks_count past the last. */
size_t scout_kb_nth_fitting(ScoutReader reader, uint32_t found, size_t n);

/** @return how many blanks fit: the rows of Tags. */
size_t scout_kb_count_fitting(ScoutReader reader, uint32_t found);

/** @return whether the blank is for this reader, passes every filter in passed and fails every
 *  one in caught: a tag that did so may be one. */
bool scout_kb_blank_behaves(
    const ScoutBlank* blank,
    ScoutReader reader,
    uint32_t passed,
    uint32_t caught);

/** @return how many blanks scout_kb_blank_behaves() takes. */
size_t scout_kb_count_behaving(ScoutReader reader, uint32_t passed, uint32_t caught);

#ifdef __cplusplus
}
#endif
