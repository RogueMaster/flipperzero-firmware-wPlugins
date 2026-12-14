#include "zb_lm1a_protocol.h"
#include <string.h>

uint8_t zb_checksum(const uint8_t* bytes, size_t size) {
    uint8_t sum = 0;
    for(size_t i = 0; i < size; ++i)
        sum += bytes[i];
    return sum;
}

size_t zb_command_read(uint16_t reg, uint8_t out[5]) {
    out[0] = 0xAA;
    out[1] = 0x80;
    out[2] = reg >> 8;
    out[3] = reg;
    out[4] = zb_checksum(out + 1, 3);
    return 5;
}

size_t zb_command_write(uint16_t reg, uint16_t value, uint8_t out[9]) {
    out[0] = 0xAA;
    out[1] = 0;
    out[2] = reg >> 8;
    out[3] = reg;
    out[4] = 0;
    out[5] = 1;
    out[6] = value >> 8;
    out[7] = value;
    out[8] = zb_checksum(out + 1, 7);
    return 9;
}

static void drop(ZbParser* p, size_t count) {
    memmove(p->bytes, p->bytes + count, p->used - count);
    p->used -= count;
}

bool zb_parser_feed(ZbParser* p, uint8_t byte, ZbFrame* f) {
    if(p->used == sizeof(p->bytes)) drop(p, 1);
    p->bytes[p->used++] = byte;
    while(p->used) {
        if(p->bytes[0] != 0xAA && p->bytes[0] != 0xEE) {
            drop(p, 1);
            continue;
        }
        if(p->used < 6) return false;
        uint16_t words = ((uint16_t)p->bytes[4] << 8) | p->bytes[5];
        if(words > sizeof(f->data) / 2) {
            p->bad_length++;
            drop(p, 1);
            continue;
        }
        size_t length = 7 + 2 * words;
        if(p->used < length) return false;
        if(zb_checksum(p->bytes + 1, length - 2) != p->bytes[length - 1]) {
            p->bad_checksum++;
            drop(p, 1);
            continue;
        }
        f->head = p->bytes[0];
        f->address = p->bytes[1];
        f->reg = ((uint16_t)p->bytes[2] << 8) | p->bytes[3];
        f->words = words;
        memcpy(f->data, p->bytes + 6, 2 * words);
        p->frames++;
        drop(p, length);
        return true;
    }
    return false;
}

bool zb_frame_distance(const ZbFrame* f, uint32_t* mm, uint16_t* quality) {
    if(!f || !mm || !quality || f->head != 0xAA || f->address != 0 || f->reg != 0x0022 ||
       f->words != 3) {
        return false;
    }
    *mm = ((uint32_t)f->data[0] << 24) | ((uint32_t)f->data[1] << 16) |
          ((uint32_t)f->data[2] << 8) | f->data[3];
    *quality = ((uint16_t)f->data[4] << 8) | f->data[5];
    return true;
}

bool zb_frame_status(const ZbFrame* f, uint16_t* status) {
    if(!f || !status || f->reg != 0x0000 || f->words != 1) return false;
    if(f->head != 0xEE && !(f->head == 0xAA && f->address == 0x80)) return false;
    *status = ((uint16_t)f->data[0] << 8) | f->data[1];
    return true;
}

bool zb_frame_error(const ZbFrame* f, uint16_t* status) {
    uint16_t code = 0;
    if(!zb_frame_status(f, &code)) return false;
    if(f->head != 0xEE && code == 0) return false;
    if(status) *status = code;
    return true;
}

bool zb_decode_bcd_mv(uint16_t raw, uint16_t* mv) {
    if(!mv) return false;
    uint16_t value = 0;
    for(int shift = 12; shift >= 0; shift -= 4) {
        uint16_t digit = (raw >> shift) & 0x0FU;
        if(digit > 9U) return false;
        value = (uint16_t)(value * 10U + digit);
    }
    *mv = value;
    return true;
}

bool zb_frame_voltage_mv(const ZbFrame* f, uint16_t* mv) {
    if(!f || !mv || f->head != 0xAA || f->address != 0x80 || f->reg != 0x0006 || f->words != 1) {
        return false;
    }
    uint16_t raw = ((uint16_t)f->data[0] << 8) | f->data[1];
    return zb_decode_bcd_mv(raw, mv);
}

const char* zb_status_text(uint16_t status) {
    switch(status) {
    case 0x0000:
        return "OK";
    case 0x0001:
        return "Low voltage";
    case 0x0002:
        return "Internal error";
    case 0x0003:
        return "Too cold";
    case 0x0004:
        return "Too hot";
    case 0x0005:
        return "Out of range";
    case 0x0006:
        return "Invalid reading";
    case 0x0007:
        return "Too bright";
    case 0x0008:
        return "Weak signal";
    case 0x0009:
        return "Signal too strong";
    case 0x000F:
        return "Unstable signal";
    case 0x0081:
        return "Invalid frame";
    default:
        if(status >= 0x000A && status <= 0x0011) return "HW fault";
        return "Module error";
    }
}
