#pragma once

#include <stddef.h>
#include <stdint.h>

#include "irs_types.h"

/* Uppercase hex, zero-padded to the width of a bit_count-bit field, no "0x".
 * Written by hand so the output does not depend on the Flipper's printf. */
void irs_format_hex(uint32_t value, uint8_t bit_count, char* out, size_t out_size);

/* "560 us", "4.5 ms" below 10 ms, "110 ms" above: short enough for a 128 px line. */
void irs_format_duration(uint32_t microseconds, char* out, size_t out_size);

/* Up to byte_count bytes of the wire from first_byte on, as "A1 02 F0". Bits
 * past bit_count read as 0, so a short last byte is padded on the right.
 * Used to page through long unrecognized frames. */
void irs_format_wire_bytes(
    const IrsWire* wire,
    uint16_t first_byte,
    uint8_t byte_count,
    char* out,
    size_t out_size);
