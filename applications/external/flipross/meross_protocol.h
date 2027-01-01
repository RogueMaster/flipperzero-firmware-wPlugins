// Meross 434 MHz sensor protocol decoder. Plain C, no Flipper dependencies (see docs/protocol.md).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MEROSS_MAX_FRAME 64

typedef enum {
    MerossTypeReport = 0x64,
    MerossTypeAck = 0x65,
    MerossTypeBroadcast = 0x66,
    MerossTypePaired = 0x67, // hub answers the broadcast of a sensor in pairing mode
} MerossType;

typedef struct {
    uint32_t dst, src;
    uint8_t type;
    uint8_t payload[MEROSS_MAX_FRAME];
    uint8_t payload_len;
    uint8_t frame[MEROSS_MAX_FRAME]; // everything after the sync word, for analysis
    uint8_t frame_len;
} MerossMsg;

typedef struct {
    uint32_t shift; // last 32 bits
    bool in_frame;
    uint8_t buf[MEROSS_MAX_FRAME];
    uint16_t bits;
    uint32_t damaged; // frames with bit errors; buf holds the last one until the next sync
} MerossDecoder;

static inline void meross_decoder_reset(MerossDecoder* d) {
    d->shift = 0;
    d->in_frame = false;
    d->bits = 0;
}

static inline uint8_t meross_crc8(const uint8_t* p, size_t n) {
    uint8_t c = 0;
    while(n--) {
        c ^= *p++;
        for(int i = 0; i < 8; i++)
            c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

static inline uint32_t meross_be32(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static inline bool meross_push_bit(MerossDecoder* d, bool bit, MerossMsg* out) {
    if(!d->in_frame) {
        d->shift = d->shift << 1 | bit;
        // 12 alternating preamble bits, then sync 2D D4
        uint32_t pre = d->shift >> 16 & 0xFFF;
        if((d->shift & 0xFFFF) == 0x2DD4 && (pre == 0xAAA || pre == 0x555)) {
            d->in_frame = true;
            d->bits = 0;
            memset(d->buf, 0, sizeof(d->buf));
        }
        return false;
    }
    if(bit) d->buf[d->bits / 8] |= 0x80 >> (d->bits % 8);
    d->bits++;
    if(d->bits % 8) return false;

    size_t n = d->bits / 8, total = (size_t)d->buf[0] + 2;
    if(total < 20 || total > MEROSS_MAX_FRAME) {
        meross_decoder_reset(d);
        return false;
    }
    if(n < total) return false;
    bool header = d->buf[1] == 0x33;
    bool ok = header && meross_crc8(d->buf, total) == 0;
    if(ok) {
        out->dst = meross_be32(d->buf + 2);
        out->src = meross_be32(d->buf + 6);
        out->type = d->buf[17];
        out->payload_len = (uint8_t)(total - 20);
        memcpy(out->payload, d->buf + 19, out->payload_len);
        out->frame_len = (uint8_t)total;
        memcpy(out->frame, d->buf, total);
    } else if(header) {
        d->damaged++;
    }
    meross_decoder_reset(d);
    return ok;
}

// Feed one FSK level period (microseconds). Returns true when *out holds a valid message.
static inline bool meross_feed(MerossDecoder* d, bool level, uint32_t us, MerossMsg* out) {
    // 9600 bit/s: bits = us * 9600 / 1e6, rounded
    uint32_t n = us > 20000 ? 200 : (us * 96 + 5000) / 10000;
    bool got = false;
    while(n--)
        got |= meross_push_bit(d, level, out);
    return got;
}

// What is known about the sender of a message
typedef enum {
    MerossKindUnknown,
    MerossKindHub,
    MerossKindLeak, // MS400, the only type verified so far
    MerossKindSensor, // sends reports, but of an unknown type
} MerossKind;

static inline MerossKind meross_kind(const MerossMsg* m) {
    if(m->type == MerossTypeAck || m->type == MerossTypePaired) return MerossKindHub;
    if(m->type != MerossTypeReport) return MerossKindUnknown;
    const uint8_t* p = m->payload;
    bool ms400 = m->payload_len == 7 && p[2] == 0x79 && p[3] == 0x82 && p[4] == 0xAD;
    return ms400 ? MerossKindLeak : MerossKindSensor;
}

// State byte of a report: 1 active (leak sensor: wet), 0 idle (dry), -1 none or unknown value
static inline int meross_state(const MerossMsg* m) {
    if(m->type != MerossTypeReport || m->payload_len < 2) return -1;
    return m->payload[1] == 0xD4 ? 1 : m->payload[1] == 0xD5 ? 0 : -1;
}

// Buzzer setting of a leak sensor: 1 on, 0 off, -1 unknown. The hub sends it in each acknowledgement,
// and the sensor confirms it in its next report.
static inline int meross_buzzer(const MerossMsg* m) {
    if(m->type == MerossTypeAck) return m->frame_len > 18 ? m->frame[18] & 1 : -1;
    if(meross_kind(m) != MerossKindLeak) return -1;
    return m->payload[6] == 0xAE ? 1 : m->payload[6] == 0xAF ? 0 : -1;
}

// Probably the battery of a leak sensor, in an unknown unit (seen: 27-36), -1 if unknown
static inline int meross_level(const MerossMsg* m) {
    return meross_kind(m) == MerossKindLeak ? m->payload[0] ^ 0xCD : -1;
}
