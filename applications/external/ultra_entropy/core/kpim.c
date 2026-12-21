/* CryptoPro CSP external gamma format. SPDX-License-Identifier: MIT */
#include "kpim.h"

const uint16_t kpim_key_counts[KPIM_COUNTS] = {10, 100, 250, 500, 1000};

uint32_t kpim_records_for_keys(uint32_t keys) {
    return 2u * keys;
}

uint32_t kpim_crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for(int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xFFFFFFFFu;
}

void kpim_record(const uint8_t segment[KPIM_SEGMENT_BYTES], uint8_t record[KPIM_RECORD_BYTES]) {
    for(uint32_t i = 0; i < KPIM_SEGMENT_BYTES; i++)
        record[i] = segment[i];
    const uint32_t crc = kpim_crc32(segment, KPIM_SEGMENT_BYTES);
    for(uint32_t i = 0; i < 4u; i++)
        record[KPIM_SEGMENT_BYTES + i] = (uint8_t)(crc >> (8u * i));
}

bool kpim_record_valid(const uint8_t record[KPIM_RECORD_BYTES]) {
    const uint32_t crc = kpim_crc32(record, KPIM_SEGMENT_BYTES);
    for(uint32_t i = 0; i < 4u; i++) {
        if(record[KPIM_SEGMENT_BYTES + i] != (uint8_t)(crc >> (8u * i))) return false;
    }
    return true;
}

void kpim_set_name(const uint8_t raw[KPIM_SET_RAW_BYTES], char out[KPIM_SET_CHARS + 1u]) {
    static const char hex[] = "0123456789abcdef";
    for(uint32_t i = 0; i < KPIM_SET_RAW_BYTES; i++) {
        out[2u * i] = hex[raw[i] >> 4];
        out[2u * i + 1u] = hex[raw[i] & 15u];
    }
    out[KPIM_SET_CHARS] = 0;
}
