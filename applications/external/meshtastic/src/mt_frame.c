// SPDX-License-Identifier: GPL-3.0-only
#include "mt_frame.h"

void mt_framer_reset(MtFramer* f) {
    f->state = MtFramerWaitStart1;
    f->len = 0;
    f->pos = 0;
}

bool mt_framer_push(MtFramer* f, uint8_t byte) {
    switch(f->state) {
    case MtFramerWaitStart1:
        if(byte == MT_FRAME_START1) {
            f->state = MtFramerWaitStart2;
        } else {
            f->noise++;
        }
        return false;

    case MtFramerWaitStart2:
        if(byte == MT_FRAME_START2) {
            f->state = MtFramerLenHi;
        } else if(byte == MT_FRAME_START1) {
            f->noise++; // the earlier 0x94 was noise; this one may start a frame
        } else {
            f->noise += 2;
            f->state = MtFramerWaitStart1;
        }
        return false;

    case MtFramerLenHi:
        f->len = (uint16_t)byte << 8;
        f->state = MtFramerLenLo;
        return false;

    case MtFramerLenLo:
        f->len |= byte;
        f->pos = 0;
        if(f->len > MT_FRAME_MAX_PAYLOAD) {
            // Not a real frame (or a corrupt one): resync on the next start byte.
            f->oversize++;
            mt_framer_reset(f);
        } else if(f->len == 0) {
            f->frames++;
            mt_framer_reset(f);
            return true;
        } else {
            f->state = MtFramerPayload;
        }
        return false;

    case MtFramerPayload:
        f->buf[f->pos++] = byte;
        if(f->pos >= f->len) {
            uint16_t len = f->len;
            f->frames++;
            mt_framer_reset(f);
            f->len = len; // keep the length readable for the caller
            return true;
        }
        return false;
    }
    mt_framer_reset(f);
    return false;
}

void mt_frame_header(uint8_t out[MT_FRAME_HEADER_SIZE], uint16_t len) {
    out[0] = MT_FRAME_START1;
    out[1] = MT_FRAME_START2;
    out[2] = (uint8_t)(len >> 8);
    out[3] = (uint8_t)(len & 0xFF);
}
