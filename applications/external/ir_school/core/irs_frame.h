#pragma once

#include "irs_types.h"

/* Rebuilds the frame the remote sent from what the firmware decoded, bit for bit
 * in the order it went out, following the encoders in the firmware's
 * lib/infrared/encoder_decoder. Knows NEC, NECext, NEC42, NEC42ext, Samsung32,
 * SIRC, SIRC15, SIRC20, RCA, Pioneer, RC5, RC5X and RC6. RC5 and RC6 carry a
 * toggle bit the firmware does not report: it is written as 0 and its profile
 * group is marked unknown. Returns false and clears the wire for anything else. */
bool irs_frame_build(const char* protocol, uint32_t address, uint32_t command, IrsWire* wire);

/* Bit index in send order; false past bit_count. */
bool irs_wire_bit(const IrsWire* wire, uint16_t index);

/* Adds one bit after the last; false when the wire is full. */
bool irs_wire_append(IrsWire* wire, bool bit);

/* length (at most 32) bits from first_bit on, the first one sent as the MSB.
 * 0 when the run does not fit inside bit_count. */
uint32_t irs_wire_read(const IrsWire* wire, uint16_t first_bit, uint8_t length);

/* Most IR protocols send fields LSB first; this turns them back into numbers. */
uint32_t irs_reverse_bits(uint32_t value, uint8_t count);
