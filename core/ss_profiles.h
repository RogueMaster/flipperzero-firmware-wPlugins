#pragma once

#include "ss_types.h"

/* A named run of bits in the display key. */
typedef struct {
    const char* label;
    uint8_t first_bit; /* counted from the MSB of the display key */
    uint8_t length; /* 0 means the whole key */
} SsBitGroup;

/* What Signal School knows about one protocol. */
typedef struct {
    const char* protocol; /* firmware protocol name */
    bool key_reversed; /* the protocol sends its fields LSB first */
    uint32_t frame_gap_us; /* shortest low pulse that separates frames or header; 0 if unknown */
    const SsBitGroup* groups;
    uint8_t group_count;
    const char* const* why_pages;
    uint8_t why_count;
} SsProfile;

/* Never returns NULL: protocols without a profile get the generic one. */
const SsProfile* ss_profile_find(const char* protocol);

uint64_t ss_reverse_bits(uint64_t key, uint8_t bit_count);

/* The key in the order people read its fields, which is what groups index. */
uint64_t ss_display_key(const SsProfile* profile, uint64_t key, uint8_t bit_count);

/* Bits a group covers within the display key, 0 if it does not fit in bit_count. */
uint64_t ss_group_mask(const SsProfile* profile, uint8_t bit_count, uint8_t group_index);
uint64_t ss_group_value(
    const SsProfile* profile,
    uint64_t key,
    uint8_t bit_count,
    uint8_t group_index);

/* Index of the first data pulse in the last complete frame, or -1 when the
 * frame start cannot be found. Bit n then occupies pulses start + 2n, +2n+1. */
int32_t ss_data_start(const SsProfile* profile, const SsCapture* capture);
