#pragma once

#include "irs_types.h"

/* A named run of bits in the wire frame. */
typedef struct {
    const char* label;
    uint8_t first_bit; /* in send order, 0 is the first bit sent */
    uint8_t length; /* 0 means the whole frame */
    bool is_unknown; /* sent, but not reported by the firmware: draw as "?" */
} IrsBitGroup;

/* One bit cell as two timed halves, signed like capture pulses: + is light on,
 * - is light off. Distance and width coding read it as mark then space;
 * Manchester as first half then second half. */
typedef struct {
    int16_t first_us;
    int16_t second_us;
} IrsBitShape;

/* What IR School knows about one protocol. Timings are the firmware's nominal ones. */
typedef struct {
    const char* protocol; /* firmware protocol name */
    IrsCoding coding;
    bool fields_lsb_first; /* fields go out least significant bit first */
    uint16_t header_mark_us; /* 0 if there is no header */
    uint16_t header_space_us;
    IrsBitShape zero;
    IrsBitShape one;
    const IrsBitGroup* groups;
    uint8_t group_count;
    const char* const* why_pages;
    uint8_t why_count;
} IrsProfile;

/* Never returns NULL: protocols without a profile get the generic one. */
const IrsProfile* irs_profile_find(const char* protocol);

/* Bits a group covers in this wire: its length, or the whole frame for 0. */
uint16_t irs_group_length(const IrsBitGroup* group, const IrsWire* wire);

/* False when the group reaches past the bits the wire holds, or is wider than 32. */
bool irs_group_fits(const IrsProfile* profile, const IrsWire* wire, uint8_t group_index);

/* The group read as a number the way people write the field: turned around for
 * LSB-first protocols, so NEC's Address group equals the decoded address.
 * 0 when the group does not fit. */
uint32_t irs_group_value(const IrsProfile* profile, const IrsWire* wire, uint8_t group_index);
