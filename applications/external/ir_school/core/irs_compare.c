#include "irs_compare.h"

#include <stdio.h>
#include <string.h>

#include "irs_frame.h"

static bool bits_differ(const IrsWire* a, const IrsWire* b, uint16_t first, uint16_t length) {
    for(uint16_t i = first; i < first + length; i++) {
        if(irs_wire_bit(a, i) != irs_wire_bit(b, i)) return true;
    }
    return false;
}

static uint16_t changed_groups(const IrsCapture* marked, const IrsCapture* latest) {
    const IrsWire* a = &marked->wire;
    const IrsWire* b = &latest->wire;
    if(a->bit_count == 0 || a->bit_count != b->bit_count) return 0;
    const IrsProfile* profile = irs_profile_find(latest->protocol);
    uint16_t groups = 0;
    for(uint8_t i = 0; i < profile->group_count; i++) {
        const IrsBitGroup* group = &profile->groups[i];
        if(bits_differ(a, b, group->first_bit, irs_group_length(group, b))) groups |= 1U << i;
    }
    return groups;
}

static void compare_bits(const IrsWire* a, const IrsWire* b, IrsComparison* comparison) {
    comparison->same_length = a->bit_count == b->bit_count;
    if(!comparison->same_length) return;
    comparison->compared_bits = a->bit_count;
    for(uint16_t i = 0; i < a->bit_count; i++)
        comparison->changed_bits += irs_wire_bit(a, i) != irs_wire_bit(b, i);
}

void irs_compare(const IrsCapture* marked, const IrsCapture* latest, IrsComparison* comparison) {
    memset(comparison, 0, sizeof(*comparison));
    comparison->same_protocol = marked->is_decoded == latest->is_decoded &&
                                strcmp(marked->protocol, latest->protocol) == 0;
    if(!comparison->same_protocol) return;

    comparison->is_decoded = latest->is_decoded;
    if(comparison->is_decoded) {
        comparison->address_changed = marked->address != latest->address;
        comparison->command_changed = marked->command != latest->command;
        comparison->changed_groups = changed_groups(marked, latest);
    } else {
        compare_bits(&marked->wire, &latest->wire, comparison);
    }
}

static void write_unrecognized(const IrsComparison* comparison, char* out, size_t out_size) {
    if(!comparison->same_length) {
        snprintf(out, out_size, "%s", "Different lengths: not\nthe same kind of signal.");
    } else if(comparison->compared_bits == 0) {
        snprintf(out, out_size, "%s", "No bits to compare.");
    } else if(comparison->changed_bits == 0) {
        snprintf(
            out, out_size, "Identical: all %u bits\nmatch.", (unsigned)comparison->compared_bits);
    } else {
        snprintf(
            out,
            out_size,
            "%u of %u bits differ.",
            (unsigned)comparison->changed_bits,
            (unsigned)comparison->compared_bits);
    }
}

static const char* decoded_sentence(const IrsComparison* comparison) {
    if(comparison->address_changed) return "Different address:\nanother device or\nanother brand.";
    if(comparison->command_changed)
        return "Only the command changed.\nSame address, so it is\nthe same device talking.";
    return "Identical: the same\nbutton again.";
}

void irs_compare_sentence(const IrsComparison* comparison, char* out, size_t out_size) {
    if(out_size == 0) return;
    if(!comparison->same_protocol) {
        snprintf(out, out_size, "%s", "Another protocol: a\ndifferent remote or brand.");
    } else if(comparison->is_decoded) {
        snprintf(out, out_size, "%s", decoded_sentence(comparison));
    } else {
        write_unrecognized(comparison, out, out_size);
    }
}
