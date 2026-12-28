#include "wmbus_slicer.h"

#include "../protocol/wmbus_3of6.h"
#include "../protocol/wmbus_crc.h"
#include "../protocol/wmbus_manchester.h"

#include <string.h>

/* The shortest L that gives the app a full link header (10 bytes without
 * CRCs). L of Format B counts its CRC. */
#define MIN_L_FORMAT_A 9
#define MIN_L_FORMAT_B 11

/* First Format A block: 10 data bytes and their CRC. */
#define BLOCK1_LEN 12

void wmbus_slicer_reset(WmbusSlicer* s) {
    s->route = WmbusRouteNone;
    s->busy = false;
    s->c_mark = false;
    s->acc = 0;
    s->acc_bits = 0;
    s->len = 0;
    s->needed = 0;
    s->block1_ok = false;
}

void wmbus_slicer_init(WmbusSlicer* s, WmbusMode mode) {
    memset(s, 0, sizeof(*s));
    s->mode = mode;
}

bool wmbus_slicer_busy(const WmbusSlicer* s) {
    return s->busy;
}

/* Decide the route on the first bytes. *taken is set when `b` belongs to
 * the C-mode sync and is no frame data. */
static WmbusSliceResult pick_route(WmbusSlicer* s, uint8_t b, bool* taken) {
    if(s->mode == WmbusModeS1) {
        s->route = WmbusRouteManchester;
    } else if(s->mode == WmbusModeT1) {
        s->route = WmbusRoute3of6;
    } else if(b == 0xCD || b == 0x3D) {
        s->route = (b == 0xCD) ? WmbusRouteNrzA : WmbusRouteNrzB;
        *taken = true;
    } else if(b == 0x54 && !s->c_mark) {
        s->c_mark = true;
        *taken = true;
    } else if(s->mode == WmbusModeC1 || s->c_mark) {
        return WmbusSliceReject;
    } else {
        s->route = WmbusRoute3of6;
    }
    return WmbusSliceMore;
}

static WmbusSliceResult slice_format_a(WmbusSlicer* s) {
    const uint8_t* f = s->data;
    size_t n = s->len;
    if(!s->needed) {
        size_t L = f[0];
        if(L < MIN_L_FORMAT_A) return WmbusSliceReject;
        /* L counts no CRCs: 2 bytes for block 1, 2 per following block of
         * up to 16 bytes. */
        s->needed = L + 1 + 2 + ((L - 9 + 15) / 16) * 2;
    }
    /* A bad first block fails the whole frame, so noise is given up after
     * 12 bytes instead of the length its random L byte claims. */
    if(!s->block1_ok && n >= BLOCK1_LEN) {
        if(wmbus_crc(f, 10) != (uint16_t)((f[10] << 8) | f[11])) return WmbusSliceReject;
        s->block1_ok = true;
    }
    if(n < s->needed) return WmbusSliceMore;
    return wmbus_crc_verify_format_a(
               f, s->needed, s->payload, sizeof(s->payload), &s->payload_len) ?
               WmbusSliceFrame :
               WmbusSliceReject;
}

static WmbusSliceResult slice_format_b(WmbusSlicer* s) {
    const uint8_t* f = s->data;
    size_t n = s->len;
    if(!s->needed) {
        if(f[0] < MIN_L_FORMAT_B) return WmbusSliceReject;
        s->needed = (size_t)f[0] + 1; /* L counts the CRCs */
    }
    if(n < s->needed) return WmbusSliceMore;
    return wmbus_crc_strip_format_b(
               f, s->needed, s->payload, sizeof(s->payload), &s->payload_len) ?
               WmbusSliceFrame :
               WmbusSliceReject;
}

/* One byte of the stream. It completes at most one frame byte: 8 chips in
 * NRZ, 12 in 3-of-6, 16 in Manchester. */
static WmbusSliceResult push_byte(WmbusSlicer* s, uint8_t b) {
    if(s->route == WmbusRouteNone) {
        bool taken = false;
        WmbusSliceResult r = pick_route(s, b, &taken);
        if(r != WmbusSliceMore || taken) return r;
    }

    unsigned per_byte = (s->route == WmbusRoute3of6)       ? 12 :
                        (s->route == WmbusRouteManchester) ? 16 :
                                                             8;
    s->acc = (s->acc << 8) | b;
    s->acc_bits += 8;
    if(s->acc_bits < per_byte) return WmbusSliceMore;
    s->acc_bits -= per_byte;

    /* The oldest `per_byte` chips, packed MSB-first for the decoders. */
    uint32_t v = (s->acc >> s->acc_bits) << (16 - per_byte);
    const uint8_t chips[2] = {(uint8_t)(v >> 8), (uint8_t)v};
    uint8_t* out = &s->data[s->len++]; /* `needed` <= sizeof(data) */
    if(s->route == WmbusRoute3of6)
        wmbus_3of6_decode(chips, per_byte, out, 1, NULL);
    else if(s->route == WmbusRouteManchester)
        wmbus_manchester_decode(chips, per_byte, WmbusManchesterIeee802, out, 8, NULL);
    else
        *out = b;

    return (s->route == WmbusRouteNrzB) ? slice_format_b(s) : slice_format_a(s);
}

WmbusSliceResult wmbus_slicer_push(WmbusSlicer* s, const uint8_t* bytes, size_t n) {
    for(size_t i = 0; i < n; i++) {
        s->busy = true;
        WmbusSliceResult r = push_byte(s, bytes[i]);
        if(r != WmbusSliceMore) {
            wmbus_slicer_reset(s);
            return r;
        }
    }
    return WmbusSliceMore;
}
