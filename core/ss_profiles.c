#include "ss_profiles.h"

#include <stddef.h>
#include <string.h>

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

/* The firmware's Princeton decoder treats a low of at least two long pulses
 * (2 x 1170 us) as the gap between frames. */
#define PRINCETON_FRAME_GAP_US 2340
/* KeeLoq data lows stay near 800 us and its header low is about 4000 us. */
#define KEELOQ_FRAME_GAP_US    2000

static const SsBitGroup princeton_groups[] = {
    {"ID", 0, 20},
    {"Button", 20, 4},
};
static const char* const princeton_why[] = {
    "Every press sends the\nsame 24 bits. They repeat\nfor as long as you hold\nthe button.",
    "The first 20 bits name\nthe remote, the last 4\nname the button. Remotes\nwith a PT2262 chip may\nsplit them another way.",
    "Nothing in it ever\nchanges. Anyone who\nrecords it can send it\nagain, and the receiver\nwill obey.",
};

static const SsBitGroup keeloq_groups[] = {
    {"Button", 0, 4},
    {"Serial", 4, 28},
    {"Hop", 32, 32},
};
static const char* const keeloq_why[] = {
    "Each press carries a\n64-bit code: a readable\nhalf, and a half called\nthe hop that is usually\nencrypted.",
    "The readable half holds\nthe remote's serial\nnumber and the button\nyou pressed.",
    "The hop hides a counter\nthat goes up with every\npress. The receiver\nrefuses old counts, so a\nused press won't work.",
    "The remote sends its last\nbit first. Pulses shows\nthe sent order, Bits shows\nit turned around.",
};

static const SsBitGroup generic_groups[] = {
    {"Key", 0, 0},
};
static const char* const generic_why[] = {
    "Flipper can decode this\nprotocol, but Signal\nSchool has no lesson\nfor it yet.",
};

static const char* const unrecognized_why[] = {
    "The radio heard a strong\nsignal, but it matches no\nprotocol Flipper knows.\nThe Pulses page shows it\nraw.",
};

static const SsProfile known_profiles[] = {
    {
        .protocol = "Princeton",
        .key_reversed = false,
        .frame_gap_us = PRINCETON_FRAME_GAP_US,
        .groups = princeton_groups,
        .group_count = COUNT_OF(princeton_groups),
        .why_pages = princeton_why,
        .why_count = COUNT_OF(princeton_why),
    },
    {
        .protocol = "KeeLoq",
        .key_reversed = true,
        .frame_gap_us = KEELOQ_FRAME_GAP_US,
        .groups = keeloq_groups,
        .group_count = COUNT_OF(keeloq_groups),
        .why_pages = keeloq_why,
        .why_count = COUNT_OF(keeloq_why),
    },
    {
        .protocol = SS_PROTOCOL_UNRECOGNIZED,
        .why_pages = unrecognized_why,
        .why_count = COUNT_OF(unrecognized_why),
    },
};

static const SsProfile generic_profile = {
    .protocol = "",
    .groups = generic_groups,
    .group_count = COUNT_OF(generic_groups),
    .why_pages = generic_why,
    .why_count = COUNT_OF(generic_why),
};

const SsProfile* ss_profile_find(const char* protocol) {
    for(size_t i = 0; i < COUNT_OF(known_profiles); i++) {
        if(strcmp(known_profiles[i].protocol, protocol) == 0) return &known_profiles[i];
    }
    return &generic_profile;
}

uint64_t ss_reverse_bits(uint64_t key, uint8_t bit_count) {
    uint64_t reversed = 0;
    for(uint8_t i = 0; i < bit_count; i++) {
        reversed = (reversed << 1) | (key & 1);
        key >>= 1;
    }
    return reversed;
}

uint64_t ss_display_key(const SsProfile* profile, uint64_t key, uint8_t bit_count) {
    return profile->key_reversed ? ss_reverse_bits(key, bit_count) : key;
}

/* Shifting a 64-bit value by 64 is undefined, so full width is its own case. */
static uint64_t low_bits(uint8_t count) {
    return count >= SS_KEY_BITS_MAX ? UINT64_MAX : (1ULL << count) - 1;
}

static uint8_t group_length(const SsBitGroup* group, uint8_t bit_count) {
    return group->length ? group->length : bit_count;
}

static bool group_fits(const SsBitGroup* group, uint8_t bit_count) {
    return bit_count > 0 && bit_count <= SS_KEY_BITS_MAX &&
           group->first_bit + group_length(group, bit_count) <= bit_count;
}

static uint8_t group_shift(const SsBitGroup* group, uint8_t bit_count) {
    return bit_count - group->first_bit - group_length(group, bit_count);
}

uint64_t ss_group_mask(const SsProfile* profile, uint8_t bit_count, uint8_t group_index) {
    const SsBitGroup* group = &profile->groups[group_index];
    if(!group_fits(group, bit_count)) return 0;
    return low_bits(group_length(group, bit_count)) << group_shift(group, bit_count);
}

uint64_t ss_group_value(
    const SsProfile* profile,
    uint64_t key,
    uint8_t bit_count,
    uint8_t group_index) {
    const SsBitGroup* group = &profile->groups[group_index];
    if(!group_fits(group, bit_count)) return 0;
    const uint64_t masked = ss_display_key(profile, key, bit_count) &
                            ss_group_mask(profile, bit_count, group_index);
    return masked >> group_shift(group, bit_count);
}

int32_t ss_data_start(const SsProfile* profile, const SsCapture* capture) {
    if(profile->frame_gap_us == 0 || capture->pulse_count == 0) return -1;
    /* The last pulse is the gap that closed the frame, so search before it. */
    for(int32_t i = (int32_t)capture->pulse_count - 2; i >= 0; i--) {
        if(capture->pulses[i] <= -(int32_t)profile->frame_gap_us) return i + 1;
    }
    return -1;
}
