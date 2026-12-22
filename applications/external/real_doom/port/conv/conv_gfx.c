// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the converter's lumps that are not maps, as jWadUtil's
 * WadProcessor makes them (github.com/FrenkelS/jWadUtil): TEXTURE1, PNAMES,
 * the PC speaker sounds and the pictures.
 */

#include <stdlib.h>

#include "conv.h"

// WadProcessor.DIVISORS: a PC speaker note as the timer's divisor
static const uint16_t divisors[128] = {
    0,    6818, 6628, 6449, 6279, 6087, 5906, 5736, 5575, 5423, 5279, 5120, 4971, 4830, 4697, 4554,
    4435, 4307, 4186, 4058, 3950, 3836, 3728, 3615, 3519, 3418, 3323, 3224, 3131, 3043, 2960, 2875,
    2794, 2711, 2633, 2560, 2485, 2415, 2348, 2281, 2213, 2153, 2089, 2032, 1975, 1918, 1864, 1810,
    1757, 1709, 1659, 1612, 1565, 1521, 1478, 1435, 1395, 1355, 1316, 1280, 1242, 1207, 1173, 1140,
    1107, 1075, 1045, 1015, 986,  959,  931,  905,  879,  854,  829,  806,  783,  760,  739,  718,
    697,  677,  658,  640,  621,  604,  586,  570,  553,  538,  522,  507,  493,  479,  465,  452,
    439,  427,  415,  403,  391,  380,  369,  359,  348,  339,  329,  319,  310,  302,  293,  285,
    276,  269,  261,  253,  246,  239,  232,  226,  219,  213,  207,  201,  195,  190,  184,  179,
};

// processTexture1: name, width, height and the patches' origin and number
static bool texture1(conv_t* c, const conv_out_t* o, const uint8_t* in, uint32_t size) {
    const uint32_t n = rd32(in);
    uint32_t out_size = 4 + 4 * n;
    for(uint32_t t = 0; t < n; t++) {
        const uint32_t ofs = rd32(in + 4 + 4 * t);
        if(ofs + 22 > size) return conv_fail(c, "a damaged TEXTURE1", NULL);
        out_size += 14 + 6 * rd16(in + ofs + 20);
    }
    uint8_t* out = malloc(out_size);
    if(!out) return conv_fail(c, "no memory for TEXTURE1", NULL);
    wr32(out, n);
    uint32_t at = 4 + 4 * n;
    for(uint32_t t = 0; t < n; t++) {
        const uint8_t* m = in + rd32(in + 4 + 4 * t);
        const uint16_t patches = rd16(m + 20);
        wr32(out + 4 + 4 * t, at);
        memcpy(out + at, m, 8); // name
        memcpy(out + at + 8, m + 12, 4); // width, height
        wr16(out + at + 12, patches);
        at += 14;
        for(uint16_t p = 0; p < patches; p++, at += 6)
            memcpy(out + at, m + 22 + 10 * p, 6); // originx, originy, patch
    }
    const bool ok = conv_emit(c, o->name_src, out, out_size);
    free(out);
    return ok;
}

// processPNames: the names upper case
static bool pnames(conv_t* c, const conv_out_t* o, uint8_t* in, uint32_t size) {
    for(uint32_t i = 4; i < size && i < 4 + 8 * rd32(in); i++)
        if(in[i] >= 'a' && in[i] <= 'z') in[i] &= 0xdf;
    return conv_emit(c, o->name_src, in, size);
}

// processSoundEffect: the notes as timer divisors
static bool dpsound(conv_t* c, const conv_out_t* o, const uint8_t* in, uint32_t size) {
    const uint16_t length = rd16(in + 2);
    if(4u + length > size) return conv_fail(c, "a damaged sound", c->in[o->name_src].name);
    uint8_t* out = malloc(2 + 2 * length);
    if(!out) return conv_fail(c, "no memory for", c->in[o->name_src].name);
    wr16(out, length);
    for(uint16_t i = 0; i < length; i++) {
        if(in[4 + i] >= 128)
            return free(out), conv_fail(c, "a note out of range in", c->in[o->name_src].name);
        wr16(out + 2 + 2 * i, divisors[in[4 + i]]);
    }
    const bool ok = conv_emit(c, o->name_src, out, 2 + 2 * length);
    free(out);
    return ok;
}

static uint32_t crc32_bytes(const uint8_t* p, uint32_t n) {
    uint32_t crc = ~0u;
    while(n--) {
        crc ^= *p++;
        for(uint8_t b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

// processSprite / processWall and compressPicture in one: column x shows
// the original column x - x % step, and a column the same as an earlier one
// is not written again (in the order jWadUtil writes them). A column at a
// time from the WAD: the header and the column table are written last.
static bool picture(conv_t* c, const conv_out_t* o, uint8_t step) {
    const conv_in_t* l = &c->in[o->data_src];
    const char* name = c->in[o->name_src].name;
    uint8_t head[8];
    if(l->size < 8 || !conv_read(c, l->pos, head, 8))
        return l->size < 8 ? conv_fail(c, "a damaged picture", name) : false;
    const uint16_t width = rd16(head);
    if(8 + 4u * width > l->size) return conv_fail(c, "a damaged picture", name);
    // per column: its offset in the input, then its place in the output; and
    // of the columns written their length and crc, to find equal ones
    uint32_t* ofs = malloc(4 * width);
    uint32_t* place = malloc(4 * width);
    uint32_t* crc = malloc(4 * width);
    uint16_t* length = malloc(2 * width);
    uint16_t* written = malloc(2 * width); // which x each written column was
    uint8_t* col = malloc(2 * CONV_COLUMN_MAX);
    bool ok = ofs && place && crc && length && written && col;
    if(!ok) conv_fail(c, "no memory for", name);
    uint16_t count = 0;
    ok = ok && conv_read(c, l->pos + 8, ofs, 4 * width) && conv_begin(c);
    if(ok) c->write_pos += 8 + 4 * width; // the header and the table, at the end
    for(uint16_t x = 0; ok && x < width; x++) {
        const uint32_t src = rd32((const uint8_t*)(ofs + x - x % step));
        const uint32_t n =
            src < l->size ? conv_read_column(c, l->pos, l->size, src, col, CONV_COLUMN_MAX) : 0;
        if(!n) {
            ok = conv_fail(c, "a damaged column in", name);
            break;
        }
        const uint32_t k = crc32_bytes(col, n);
        int32_t same = -1;
        for(uint16_t w = 0; w < count && same < 0; w++) {
            const uint16_t e = written[w];
            if(length[e] != n || crc[e] != k) continue;
            const uint32_t esrc = rd32((const uint8_t*)(ofs + e - e % step));
            if(conv_read_column(
                   c, l->pos, l->size, esrc, col + CONV_COLUMN_MAX, CONV_COLUMN_MAX) == n &&
               memcmp(col, col + CONV_COLUMN_MAX, n) == 0)
                same = e;
        }
        length[x] = n, crc[x] = k;
        if(same >= 0)
            place[x] = place[same];
        else {
            place[x] = c->write_pos - c->lump_start;
            written[count++] = x;
            ok = conv_append(c, col, n);
        }
    }
    // the header and the column table
    for(uint16_t x = 0; ok && x < width; x++)
        wr32((uint8_t*)(ofs + x), place[x]);
    ok = ok && conv_write_at(c, c->lump_start, head, 8) &&
         conv_write_at(c, c->lump_start + 8, ofs, 4 * width) && conv_end(c, o->name_src);
    free(ofs), free(place), free(crc), free(length), free(written), free(col);
    return ok;
}

bool conv_gfx_lump(conv_t* c, const conv_out_t* o) {
    switch(o->kind) // the pictures a column at a time
    {
    case K_SPRITE:
        return picture(c, o, 2);
    case K_WALL:
        return picture(c, o, 4);
    case K_PICTURE:
        return picture(c, o, 1);
    }
    uint8_t* in = conv_load(c, o->data_src);
    if(!in) return false;
    const uint32_t size = c->in[o->data_src].size;
    bool ok;
    switch(o->kind) {
    case K_TEXTURE1:
        ok = texture1(c, o, in, size);
        break;
    case K_PNAMES:
        ok = pnames(c, o, in, size);
        break;
    case K_DPSOUND:
        ok = dpsound(c, o, in, size);
        break;
    default:
        ok = conv_fail(c, "an unknown lump kind", c->in[o->name_src].name);
    }
    free(in);
    return ok;
}
