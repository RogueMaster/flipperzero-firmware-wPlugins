#include "gift_pack.h"
#include "link_proto.h"
#include <string.h>

bool pack_parse_header(const uint8_t* d, size_t length, PackHeader* out) {
    if(length < PACK_HEADER_SIZE || memcmp(d, "UDSP", 4) != 0 || d[4] != 2) return false;
    memset(out, 0, sizeof(*out));
    out->kind = d[7];
    out->channel = d[5];
    out->frame_count = d[6];
    out->interval_us = link_get_u32(d + 8);
    out->dwell_us = link_get_u32(d + 12);
    memcpy(out->title, d + 0x10, 32);
    memcpy(out->game, d + 0x30, 16);
    memcpy(out->where, d + 0x40, 32);
    out->species = d[0x60] | (d[0x61] << 8);
    out->card = d[0x62] | (d[0x63] << 8);
    return out->channel >= 1 && out->channel <= 13 && out->frame_count >= 1 &&
           out->frame_count <= PACK_MAX_FRAMES;
}

uint32_t pack_crc32(uint32_t crc, const uint8_t* data, size_t length) {
    crc = ~crc;
    while(length--) {
        crc ^= *data++;
        for(int i = 0; i < 8; i++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}
