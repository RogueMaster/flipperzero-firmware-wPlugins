#include "ss_format.h"

#include <stdio.h>

#define BITS_PER_HEX_DIGIT 4
#define HZ_PER_MHZ         1000000
#define HZ_PER_CENTI_MHZ   10000

void ss_format_hex(uint64_t value, uint8_t bit_count, char* out, size_t out_size) {
    static const char digits[] = "0123456789ABCDEF";
    const uint8_t digit_count = (bit_count + BITS_PER_HEX_DIGIT - 1) / BITS_PER_HEX_DIGIT;
    size_t written = 0;
    for(; written < digit_count && written + 1 < out_size; written++) {
        const uint8_t shift = (digit_count - 1 - written) * BITS_PER_HEX_DIGIT;
        out[written] = digits[(value >> shift) & 0xF];
    }
    out[written] = '\0';
}

void ss_format_frequency(uint32_t frequency_hz, char* out, size_t out_size) {
    snprintf(
        out,
        out_size,
        "%u.%02u MHz",
        (unsigned)(frequency_hz / HZ_PER_MHZ),
        (unsigned)((frequency_hz % HZ_PER_MHZ) / HZ_PER_CENTI_MHZ));
}
