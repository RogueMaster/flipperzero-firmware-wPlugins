#include "link_proto.h"
#include <string.h>

uint16_t link_crc16(uint16_t crc, const uint8_t* data, size_t length) {
    while(length--) {
        crc ^= (uint16_t)(*data++ << 8);
        for(int i = 0; i < 8; i++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

size_t link_encode(uint8_t* out, uint8_t type, const uint8_t* payload, size_t length) {
    if(length > LINK_MAX_PAYLOAD) return 0;
    out[0] = 0xA5;
    out[1] = 0x5A;
    out[2] = type;
    out[3] = (uint8_t)length;
    out[4] = (uint8_t)(length >> 8);
    if(length) memcpy(out + 5, payload, length);
    const uint16_t crc = link_crc16(0xFFFF, out + 2, length + 3);
    out[5 + length] = (uint8_t)crc;
    out[6 + length] = (uint8_t)(crc >> 8);
    return length + LINK_OVERHEAD;
}

enum {
    S_SYNC1,
    S_SYNC2,
    S_TYPE,
    S_LEN1,
    S_LEN2,
    S_DATA,
    S_CRC1,
    S_CRC2
};

bool link_feed(LinkParser* p, uint8_t b) {
    switch(p->state) {
    case S_SYNC1:
        if(b == 0xA5) p->state = S_SYNC2;
        return false;
    case S_SYNC2:
        p->state = b == 0x5A ? S_TYPE : (b == 0xA5 ? S_SYNC2 : S_SYNC1);
        return false;
    case S_TYPE:
        p->type = b;
        p->crc = link_crc16(0xFFFF, &b, 1);
        p->state = S_LEN1;
        return false;
    case S_LEN1:
        p->length = b;
        p->crc = link_crc16(p->crc, &b, 1);
        p->state = S_LEN2;
        return false;
    case S_LEN2:
        p->length |= (uint16_t)(b << 8);
        p->crc = link_crc16(p->crc, &b, 1);
        p->have = 0;
        p->state = p->length > LINK_MAX_PAYLOAD ? S_SYNC1 : (p->length ? S_DATA : S_CRC1);
        return false;
    case S_DATA:
        p->payload[p->have++] = b;
        p->crc = link_crc16(p->crc, &b, 1);
        if(p->have == p->length) p->state = S_CRC1;
        return false;
    case S_CRC1:
        p->crc_low = b;
        p->state = S_CRC2;
        return false;
    default:
        p->state = S_SYNC1;
        return (uint16_t)(p->crc_low | (b << 8)) == p->crc;
    }
}
