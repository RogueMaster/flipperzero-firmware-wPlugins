#include "ss_compare.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define LABEL_MAX 16

static uint8_t count_bits(uint64_t value) {
    uint8_t count = 0;
    for(; value; value &= value - 1)
        count++;
    return count;
}

SsComparison ss_compare(const SsCapture* marked, const SsCapture* latest) {
    SsComparison comparison = {0};
    comparison.same_protocol = marked->bit_count == latest->bit_count &&
                               marked->reported_bits == latest->reported_bits &&
                               strcmp(marked->protocol, latest->protocol) == 0;
    if(!comparison.same_protocol) return comparison;

    const SsProfile* profile = ss_profile_find(latest->protocol);
    comparison.diff_mask = ss_display_key(profile, marked->key, marked->bit_count) ^
                           ss_display_key(profile, latest->key, latest->bit_count);
    comparison.changed_bits = count_bits(comparison.diff_mask);
    for(uint8_t i = 0; i < profile->group_count; i++) {
        if(comparison.diff_mask & ss_group_mask(profile, latest->bit_count, i))
            comparison.changed_groups |= 1U << i;
    }
    return comparison;
}

static bool group_changed(
    const SsComparison* comparison,
    const SsProfile* profile,
    const char* label) {
    for(uint8_t i = 0; i < profile->group_count; i++) {
        if(strcmp(profile->groups[i].label, label) == 0)
            return comparison->changed_groups & (1U << i);
    }
    return false;
}

static const char* identical_sentence(SsKind kind) {
    switch(kind) {
    case SsKindFixed:
        return "Identical. A fixed code\nrepeats exactly.";
    case SsKindRolling:
        return "Identical. Probably the\nsame press.";
    default:
        return "Identical.";
    }
}

/* Index of the one group that changed, or -1. Protocols with a single group
 * have nothing to contrast it with, so they report a bit count instead. */
static int only_changed_group(const SsComparison* comparison, const SsProfile* profile) {
    if(profile->group_count < 2 || count_bits(comparison->changed_groups) != 1) return -1;
    int index = 0;
    while(!(comparison->changed_groups & (1U << index)))
        index++;
    return index;
}

static void write_only_group(const char* label, char* out, size_t out_size) {
    char lowered[LABEL_MAX];
    size_t i = 0;
    for(; label[i] && i < LABEL_MAX - 1; i++)
        lowered[i] = tolower((unsigned char)label[i]);
    lowered[i] = '\0';
    snprintf(out, out_size, "Only the %s bits\nchanged.", lowered);
}

void ss_compare_sentence(
    const SsComparison* comparison,
    const SsCapture* latest,
    char* out,
    size_t out_size) {
    const SsProfile* profile = ss_profile_find(latest->protocol);
    const int only_group = only_changed_group(comparison, profile);

    if(!comparison->same_protocol) {
        snprintf(out, out_size, "%s", "Different protocols,\nnothing to compare.");
    } else if(latest->bit_count == 0) {
        snprintf(out, out_size, "%s", "No decoded bits to\ncompare.");
    } else if(comparison->diff_mask == 0 && latest->key_is_partial) {
        snprintf(out, out_size, "%s", "The part shown is the\nsame. The rest may not be.");
    } else if(comparison->diff_mask == 0) {
        snprintf(out, out_size, "%s", identical_sentence(latest->kind));
    } else if(
        group_changed(comparison, profile, "Hop") &&
        !group_changed(comparison, profile, "Serial")) {
        snprintf(out, out_size, "%s", "The hop changed, the\nserial stayed the same.");
    } else if(only_group >= 0) {
        write_only_group(profile->groups[only_group].label, out, out_size);
    } else if(latest->bit_count != latest->reported_bits) {
        /* The key is wider or narrower than the code, so a total would mislead. */
        snprintf(out, out_size, "%u bits changed.", (unsigned)comparison->changed_bits);
    } else {
        snprintf(
            out,
            out_size,
            "%u of %u bits changed.",
            (unsigned)comparison->changed_bits,
            (unsigned)latest->bit_count);
    }
}
