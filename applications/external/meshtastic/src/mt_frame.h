// Meshtastic serial framing: 0x94 0xC3, 16-bit big-endian length, protobuf bytes.
// Pure C with no Flipper dependencies, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MT_FRAME_START1      0x94
#define MT_FRAME_START2      0xC3
#define MT_FRAME_HEADER_SIZE 4
#define MT_FRAME_MAX_PAYLOAD 512

typedef enum {
    MtFramerWaitStart1,
    MtFramerWaitStart2,
    MtFramerLenHi,
    MtFramerLenLo,
    MtFramerPayload,
} MtFramerState;

typedef struct {
    MtFramerState state;
    uint16_t len;
    uint16_t pos;
    uint32_t frames; // complete frames
    uint32_t oversize; // frames dropped for a length over MT_FRAME_MAX_PAYLOAD
    uint32_t noise; // bytes outside any frame (firmware debug text and the like)
    uint8_t buf[MT_FRAME_MAX_PAYLOAD];
} MtFramer;

void mt_framer_reset(MtFramer* f);

// Feed one byte. Returns true when buf[0..len) holds a complete frame payload;
// the caller must use it before the next push.
bool mt_framer_push(MtFramer* f, uint8_t byte);

// Writes the 4-byte header for a payload of len bytes.
void mt_frame_header(uint8_t out[MT_FRAME_HEADER_SIZE], uint16_t len);
