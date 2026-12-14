#include "rd_hash.h"

#define FNV_PRIME 16777619UL

uint32_t rd_hash_byte(uint32_t hash, uint8_t byte) {
    return (hash ^ byte) * FNV_PRIME;
}

uint32_t rd_hash_bytes(uint32_t hash, const void* data, size_t size) {
    const uint8_t* bytes = data;
    for(size_t i = 0; i < size; i++)
        hash = rd_hash_byte(hash, bytes[i]);
    return hash;
}
