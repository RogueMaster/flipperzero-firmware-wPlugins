#include "pacs_bits.h"

bool seader_pacs_bits_unpack(const uint8_t* bits, size_t bits_len, SeaderPacsBits* out) {
    if(!bits || !out || bits_len < 2U || bits_len > 9U || bits[0] > 7U) {
        return false;
    }

    const size_t payload_len = bits_len - 1U;
    const uint8_t unused_bits = bits[0];
    const size_t bit_length = payload_len * 8U - unused_bits;
    if(bit_length == 0U || bit_length > 64U ||
       (bits[bits_len - 1U] & ((1U << unused_bits) - 1U)) != 0U) {
        return false;
    }

    uint64_t value = 0U;
    for(size_t i = 1U; i < bits_len; ++i) {
        value = (value << 8U) | bits[i];
    }
    out->bit_length = (uint8_t)bit_length;
    out->value = value >> unused_bits;
    return true;
}
