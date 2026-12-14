#include "irs_format.h"

#include <stdio.h>

#define BITS_PER_HEX_DIGIT  4
#define BITS_PER_BYTE       8
#define HEX_DIGITS_PER_BYTE 2
#define US_PER_MS           1000
#define US_PER_TENTH_MS     100
/* From here on a tenth of a millisecond is noise next to the whole value. */
#define WHOLE_MS_FROM_US    10000

static const char hex_digits[] = "0123456789ABCDEF";

void irs_format_hex(uint32_t value, uint8_t bit_count, char* out, size_t out_size) {
    if(out_size == 0) return;
    uint8_t digit_count = (bit_count + BITS_PER_HEX_DIGIT - 1) / BITS_PER_HEX_DIGIT;
    if(digit_count == 0) digit_count = 1;
    size_t written = 0;
    for(; written < digit_count && written + 1 < out_size; written++) {
        const uint8_t shift = (digit_count - 1 - written) * BITS_PER_HEX_DIGIT;
        out[written] = hex_digits[(value >> shift) & 0xF];
    }
    out[written] = '\0';
}

void irs_format_duration(uint32_t microseconds, char* out, size_t out_size) {
    if(microseconds < US_PER_MS) {
        snprintf(out, out_size, "%u us", (unsigned)microseconds);
    } else if(microseconds < WHOLE_MS_FROM_US) {
        snprintf(
            out,
            out_size,
            "%u.%u ms",
            (unsigned)(microseconds / US_PER_MS),
            (unsigned)((microseconds % US_PER_MS) / US_PER_TENTH_MS));
    } else {
        snprintf(out, out_size, "%u ms", (unsigned)(microseconds / US_PER_MS));
    }
}

static uint8_t wire_byte(const IrsWire* wire, uint16_t index) {
    const uint16_t first_bit = index * BITS_PER_BYTE;
    const uint16_t bits_left = wire->bit_count - first_bit;
    const uint8_t mask =
        bits_left >= BITS_PER_BYTE ? 0xFF : (uint8_t)(0xFF << (BITS_PER_BYTE - bits_left));
    return wire->bits[index] & mask;
}

void irs_format_wire_bytes(
    const IrsWire* wire,
    uint16_t first_byte,
    uint8_t byte_count,
    char* out,
    size_t out_size) {
    if(out_size == 0) return;
    const uint16_t total_bytes = (wire->bit_count + BITS_PER_BYTE - 1) / BITS_PER_BYTE;
    size_t written = 0;
    for(uint16_t index = first_byte; index < total_bytes && index < first_byte + byte_count;
        index++) {
        const size_t needed = (written ? 1 : 0) + HEX_DIGITS_PER_BYTE;
        if(written + needed + 1 > out_size) break;
        if(written) out[written++] = ' ';
        const uint8_t value = wire_byte(wire, index);
        out[written++] = hex_digits[value >> BITS_PER_HEX_DIGIT];
        out[written++] = hex_digits[value & 0xF];
    }
    out[written] = '\0';
}
