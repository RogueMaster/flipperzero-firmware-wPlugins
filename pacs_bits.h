#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t bit_length;
    uint64_t value;
} SeaderPacsBits;

/* The first byte is the ASN.1 BIT STRING unused-bit count. */
bool seader_pacs_bits_unpack(const uint8_t* bits, size_t bits_len, SeaderPacsBits* out);
