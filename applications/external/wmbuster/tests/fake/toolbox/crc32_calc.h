#pragma once
/* The firmware's CRC-32 for the host tests. */
#include <stddef.h>
#include <stdint.h>

static inline uint32_t crc32_calc_buffer(uint32_t crc, const void* buffer, size_t size) {
    const uint8_t* p = buffer;
    crc = ~crc;
    while(size--) {
        crc ^= *p++;
        for(int i = 0; i < 8; i++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}
