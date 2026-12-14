#ifndef WBLP_H
#define WBLP_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    WBLP_VERSION = 1,
    WBLP_MAX = 512,
    WBLP_HEADER = 9,
    WBLP_BODY = WBLP_HEADER + WBLP_MAX + 2,
    WBLP_WIRE = 2 * WBLP_BODY + 2,
    WBLP_HELLO = 1,
    WBLP_HELLO_ACK = 2,
    WBLP_PING = 3,
    WBLP_PONG = 4,
    WBLP_GET_INFO = 5,
    WBLP_INFO = 6,
    WBLP_SHUTDOWN = 7,
    WBLP_BYE = 8,
    WBLP_INFO_SIZE = 16,
    WBLP_BAUD = 115200
};

typedef struct {
    uint8_t bytes[WBLP_BODY];
    size_t used;
    uint32_t crc_errors;
    bool active;
    bool escape;
} WblpDecoder;

typedef struct {
    uint8_t version, type;
    uint16_t sequence, size;
    const uint8_t* payload;
} WblpFrame;

static inline uint16_t wblp_u16(const uint8_t* p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t wblp_u32(const uint8_t* p) {
    return (uint32_t)wblp_u16(p) | ((uint32_t)wblp_u16(p + 2) << 16);
}

static inline void wblp_put32(uint8_t* p, uint32_t value) {
    for(size_t i = 0; i < 4; ++i)
        p[i] = (uint8_t)(value >> (8 * i));
}

static inline uint16_t wblp_crc(const uint8_t* bytes, size_t count) {
    uint16_t crc = 0xffff;
    while(count--) {
        crc ^= (uint16_t)(*bytes++) << 8;
        for(unsigned bit = 0; bit < 8; ++bit) {
            const bool top = (crc & 0x8000) != 0;
            crc = (uint16_t)(crc << 1);
            if(top) crc ^= 0x1021;
        }
    }
    return crc;
}

static inline size_t wblp_encode(
    uint8_t out[WBLP_WIRE],
    uint8_t type,
    uint16_t seq,
    const uint8_t* payload,
    uint16_t size) {
    if(size > WBLP_MAX || (size && !payload)) return 0;
    uint8_t body[WBLP_BODY] = {
        'W',
        'B',
        WBLP_VERSION,
        type,
        0,
        (uint8_t)seq,
        (uint8_t)(seq >> 8),
        (uint8_t)size,
        (uint8_t)(size >> 8)};
    if(size) memcpy(body + WBLP_HEADER, payload, size);
    const size_t end = WBLP_HEADER + size;
    const uint16_t crc = wblp_crc(body, end);
    body[end] = (uint8_t)crc;
    body[end + 1] = (uint8_t)(crc >> 8);
    size_t used = 0;
    out[used++] = 0x7e;
    for(size_t i = 0; i < end + 2; ++i) {
        uint8_t byte = body[i];
        if(byte == 0x7e || byte == 0x7d) {
            out[used++] = 0x7d;
            byte ^= 0x20;
        }
        out[used++] = byte;
    }
    out[used++] = 0x7e;
    volatile uint8_t* scratch = body;
    for(size_t i = 0; i < end + 2; ++i)
        scratch[i] = 0;
    return used;
}

/* The frame borrows decoder storage until the next byte is consumed. */
static inline bool wblp_feed(WblpDecoder* d, uint8_t byte, WblpFrame* frame) {
    if(byte == 0x7e) {
        const size_t used = d->used;
        const bool complete = d->active && !d->escape && used >= WBLP_HEADER + 2;
        d->used = 0;
        d->active = true;
        d->escape = false;
        if(!complete) return false;
        const uint8_t* p = d->bytes;
        const uint16_t size = wblp_u16(p + 7);
        if(p[0] != 'W' || p[1] != 'B' || p[4] != 0 || size > WBLP_MAX ||
           used != (size_t)WBLP_HEADER + size + 2)
            return false;
        if(wblp_crc(p, used - 2) != wblp_u16(p + used - 2)) {
            ++d->crc_errors;
            return false;
        }
        frame->version = p[2];
        frame->type = p[3];
        frame->sequence = wblp_u16(p + 5);
        frame->size = size;
        frame->payload = p + WBLP_HEADER;
        return true;
    }
    if(!d->active) return false;
    if(d->escape) {
        d->escape = false;
        if(byte != 0x5e && byte != 0x5d) {
            d->active = false;
            return false;
        }
        byte ^= 0x20;
    } else if(byte == 0x7d) {
        d->escape = true;
        return false;
    }
    if(d->used == WBLP_BODY) {
        d->active = false;
        return false;
    }
    d->bytes[d->used++] = byte;
    return false;
}
#endif
