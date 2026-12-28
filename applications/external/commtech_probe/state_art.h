/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* Decoder for the animated screens' files (all in files/ but splash.bin; format "CTA1"). Same packing as
   pod_decode.h, but the frame table is in the file. No heap calls. The caller owns the unchanging file and
   one state in a locked view model. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
typedef struct {
    const uint8_t* offsets;
    const uint8_t* shifts;
    const uint8_t* stream;
    uint16_t count, next;
    uint8_t fps;
    bool loop;
    uint8_t pixels[1024];
} StateArt;

static inline uint16_t art_u16(const uint8_t* p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static inline bool art_open(StateArt* s, const uint8_t* file, size_t size) {
    memset(s, 0, sizeof *s);
    if(!file || size < 17 || size > 16000 || memcmp(file, "CTA1", 4) || file[4] != 128 ||
       file[5] != 64 || !file[6] || file[6] > 12 || file[7] > 1)
        return false;
    unsigned n = art_u16(file + 8), bytes = art_u16(file + 10);
    if(!n || n > 255 || !bytes || size != 14u + 3u * n + bytes) return false;
    const uint8_t* table = file + 12;
    const uint8_t* shift = table + 2 * (n + 1);
    if(art_u16(table) || !art_u16(table + 2) || art_u16(table + 2 * n) != bytes || shift[0])
        return false;
    for(unsigned j = 0; j < n; j++) {
        if(art_u16(table + 2 * j) > art_u16(table + 2 * j + 2) || shift[j] > 127) return false;
    }
    s->offsets = table;
    s->shifts = shift;
    s->stream = shift + n;
    s->count = n;
    s->fps = file[6];
    s->loop = file[7] != 0;
    return true;
}

/* Pass elapsed ticks in animation frames. NULL means use text only. */
static inline const uint8_t* art_frame(StateArt* s, uint32_t tick) {
    if(!s->stream) return NULL;
    unsigned step = s->loop ? tick % s->count : (tick >= s->count ? (unsigned)s->count - 1 : tick);
    if(s->next > step + 1) s->next = 0;
    if(!s->next) memset(s->pixels, 0, sizeof s->pixels);
    while(s->next <= step) {
        unsigned frame = s->next++;
        unsigned pos = 0, i = art_u16(s->offsets + frame * 2),
                 end = art_u16(s->offsets + frame * 2 + 2);
        unsigned n = s->shifts[frame];
        if(n) {
            int bytes = (int)(n / 8);
            unsigned bits = n % 8;
            for(unsigned y = 0; y < 64; y++) {
                uint8_t* row = s->pixels + y * 16;
                for(int x = 15; x >= 0; x--) {
                    int src = x - bytes;
                    unsigned v = src >= 0 ? (unsigned)row[src] << bits : 0;
                    if(src > 0) v |= (unsigned)row[src - 1] >> (8 - bits);
                    row[x] = (uint8_t)v;
                }
            }
        }
        if(i == end) continue;
        while(i < end) {
            unsigned op = s->stream[i++];
            unsigned count = (op & 63u) + (op < 128 ? 1u : op < 192 ? 2u : 3u);
            if(pos + count > sizeof s->pixels) goto bad;
            if(op < 64) {
                if(i + count > end) goto bad;
                memcpy(s->pixels + pos, s->stream + i, count);
                i += count;
            } else if(op >= 128) {
                if(i >= end) goto bad;
                unsigned arg = s->stream[i++];
                if(op < 192)
                    memset(s->pixels + pos, arg, count);
                else {
                    if(!arg || arg > pos) goto bad;
                    for(unsigned j = 0; j < count; j++)
                        s->pixels[pos + j] = s->pixels[pos + j - arg];
                }
            } else if(!frame)
                goto bad;
            pos += count;
        }
        if(pos != sizeof s->pixels) goto bad;
    }
    return s->pixels;
bad:
    memset(s, 0, sizeof *s);
    return NULL;
}
