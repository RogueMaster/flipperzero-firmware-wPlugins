/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
#include "chip_file.h"
#include <string.h>

uint32_t chip_file_crc(uint32_t crc, const uint8_t* data, uint32_t n) {
    crc = ~crc;
    while(n--) {
        crc ^= *data++;
        for(int i = 0; i < 8; i++)
            crc = (crc >> 1) ^ (0xEDB88320U & -(crc & 1));
    }
    return ~crc;
}

static void put(uint8_t* p, uint32_t v, int bytes) {
    for(int i = 0; i < bytes; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t get(const uint8_t* p, int bytes) {
    uint32_t v = 0;
    for(int i = 0; i < bytes; i++)
        v |= (uint32_t)p[i] << (8 * i);
    return v;
}

uint32_t chip_file_header(
    uint8_t* out,
    const uint8_t* bits,
    uint32_t nbits,
    uint32_t quality,
    const uint8_t* id) {
    const uint32_t len = id ? 24 : 16;
    memset(out, 0, len);
    memcpy(out, id ? "CTC2" : "CTC1", 4);
    put(out + 4, nbits, 2);
    put(out + 6, quality, 2);
    if(id) memcpy(out + 16, id, CHIP_ID_BYTES);
    const uint32_t crc = chip_file_crc(chip_file_crc(0, out, 8), out + 16, len - 16);
    put(out + 8, chip_file_crc(crc, bits, chip_file_bytes(nbits)), 4);
    return len;
}

bool chip_file_parse(const uint8_t* h, uint32_t file_size, ChipFileInfo* info) {
    if(file_size < CHIP_FILE_HEADER) return false;
    info->has_id = memcmp(h, "CTC2", 4) == 0;
    if(!info->has_id && memcmp(h, "CTC1", 4) != 0) return false;
    info->header = info->has_id ? 24 : 16;
    if(info->has_id) memcpy(info->id, h + 16, CHIP_ID_BYTES);
    info->nbits = get(h + 4, 2);
    info->quality = get(h + 6, 2);
    info->crc = get(h + 8, 4);
    return info->nbits && info->nbits <= CHIP_FILE_MAX_BITS &&
           file_size == info->header + chip_file_bytes(info->nbits);
}
