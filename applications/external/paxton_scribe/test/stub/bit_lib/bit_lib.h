#pragma once

static inline void bit_lib_num_to_bytes_be(uint64_t src, uint8_t len, uint8_t* dest) {
    for(int i = 0; i < len; i++)
        dest[i] = src >> (8 * (len - 1 - i));
}
static inline uint64_t bit_lib_bytes_to_num_be(const uint8_t* src, uint8_t len) {
    uint64_t number = 0;
    for(int i = 0; i < len; i++)
        number = number << 8 | src[i];
    return number;
}
