// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the converter's maps, as jWadUtil's MapProcessor makes them
 * (github.com/FrenkelS/jWadUtil): things without the multiplayer ones, lines
 * with their vertexes, sides as bytes and packed, segs with their vertexes,
 * sides and sectors, a byte per subsector, sectors with a colour for a flat,
 * the blockmap's lists shared. The output's map lumps come in the IWAD's
 * order (THINGS .. BLOCKMAP, no VERTEXES); the lines and sides are made when
 * LINEDEFS is due and kept until SEGS is written.
 */

#include <stdlib.h>

#include "conv.h"

enum {
    ML_THINGS = 1,
    ML_LINEDEFS,
    ML_SIDEDEFS,
    ML_VERTEXES,
    ML_SEGS,
    ML_SSECTORS,
    ML_NODES,
    ML_SECTORS,
    ML_REJECT,
    ML_BLOCKMAP
};

#define LINE_SIZE   15 // v1 x y, v2 x y, side 0 1 (shorts), flags, special, tag (bytes)
#define SIDE_SIZE   7 // texture offset (short), row offset, top, bottom, mid, sector (bytes)
#define NO_INDEX    0xffff
#define ML_TWOSIDED 4

struct conv_map {
    uint16_t marker; // the E1Mn lump
    uint8_t* lines; // packed sides' numbers
    uint16_t line_count;
    uint8_t* sides; // packed
    uint16_t side_count;
};

static bool fits_byte(int32_t v) {
    return v >= -128 && v < 256;
}

// --- THINGS: x, y, type, angle / 45, options; not the other players' starts
// and deathmatch starts, nor the multiplayer things

static bool things(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size) {
    uint8_t* out = malloc(size ? size : 1);
    if(!out) return conv_fail(c, "no memory for THINGS", NULL);
    uint32_t n = 0;
    for(uint32_t at = 0; at + 10 <= size; at += 10) {
        const int16_t angle = rd16(in + at + 4), type = rd16(in + at + 6),
                      options = rd16(in + at + 8);
        if(type == 2 || type == 3 || type == 4 || type == 11 || (options & 16)) continue;
        if(angle / 45 < 0 || angle / 45 > 255 || !fits_byte(options))
            return free(out), conv_fail(c, "a thing out of range", NULL);
        memcpy(out + n, in + at, 4); // x, y
        memcpy(out + n + 4, in + at + 6, 2); // type
        out[n + 6] = angle / 45;
        out[n + 7] = options;
        n += 8;
    }
    const bool ok = conv_emit(c, name_src, out, n);
    free(out);
    return ok;
}

// --- the texture names of TEXTURE1, for the sides' numbers

static bool texture_names(conv_t* c, uint8_t** names, uint16_t* count) {
    const int16_t t = conv_find(c, "TEXTURE1");
    uint8_t* tex = t < 0 ? NULL : conv_load(c, t);
    if(!tex) return t < 0 ? conv_fail(c, "TEXTURE1 is missing", NULL) : false;
    const uint32_t n = rd32(tex), size = c->in[t].size;
    *names = malloc(8 * n + 1);
    if(!*names) return free(tex), conv_fail(c, "no memory for the texture names", NULL);
    for(uint32_t i = 0; i < n; i++) {
        const uint32_t ofs = rd32(tex + 4 + 4 * i);
        if(ofs + 8 > size) return free(tex), conv_fail(c, "a damaged TEXTURE1", NULL);
        for(uint8_t k = 0; k < 8; k++) {
            char ch = tex[ofs + k];
            (*names)[8 * i + k] = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
        }
    }
    *count = n;
    free(tex);
    return true;
}

// toStringUpperCase: upper case, ended by the first zero (the trim)
static void name8(char* out, const uint8_t* in) {
    uint8_t k = 0;
    for(; k < 8 && in[k]; k++)
        out[k] = in[k] >= 'a' && in[k] <= 'z' ? in[k] - ('a' - 'A') : in[k];
    for(; k < 8; k++)
        out[k] = 0;
}

// getTextureNumForName: its index, 0 for none
static int32_t texture_num(const uint8_t* names, uint16_t count, const uint8_t* raw) {
    char n[8];
    name8(n, raw);
    for(uint16_t i = 0; i < count; i++) {
        char m[8];
        name8(m, names + 8 * i);
        if(memcmp(n, m, 8) == 0) return i;
    }
    return 0;
}

// --- LINEDEFS and SIDEDEFS: processLinedefs, processSidedefs, packSidedefs.
// The lines and sides are read a record at a time (SIDEDEFS is a map's
// biggest lump); the packed sides grow as they come.

// a side as bytes: texture offset, row offset, top, bottom, mid, sector
static bool read_side(
    conv_t* c,
    const struct conv_map* m,
    const uint8_t* names,
    uint16_t name_count,
    uint16_t num,
    uint8_t* d) {
    uint8_t s[30];
    if(!conv_read(c, c->in[m->marker + ML_SIDEDEFS].pos + 30 * (uint32_t)num, s, 30)) return false;
    const int16_t rowoffset = rd16(s + 2), sector = rd16(s + 28);
    const int32_t top = texture_num(names, name_count, s + 4),
                  bottom = texture_num(names, name_count, s + 12),
                  mid = texture_num(names, name_count, s + 20);
    if(!fits_byte(rowoffset) || !fits_byte(sector) || top > 255 || bottom > 255 || mid > 255)
        return conv_fail(c, "a side does not fit in bytes", NULL);
    memcpy(d, s, 2);
    d[2] = rowoffset, d[3] = top, d[4] = bottom, d[5] = mid, d[6] = sector;
    return true;
}

static bool make_lines_and_sides(conv_t* c, struct conv_map* m) {
    uint8_t *names = NULL, *sides = NULL, *special = NULL;
    uint16_t name_count = 0;
    bool ok = texture_names(c, &names, &name_count);
    const uint32_t vpos = c->in[m->marker + ML_VERTEXES].pos,
                   vcount = c->in[m->marker + ML_VERTEXES].size / 4;
    const conv_in_t* ld = &c->in[m->marker + ML_LINEDEFS];
    const uint16_t lcount = ld->size / 14;
    const uint32_t raw_count = c->in[m->marker + ML_SIDEDEFS].size / 30;

    // the lines, their sides packed: a line with a special gets sides of its
    // own, the others share sides that are the same
    uint32_t capacity = raw_count + 16;
    if(ok && (!(m->lines = malloc(LINE_SIZE * lcount + 1)) ||
              !(sides = malloc(SIDE_SIZE * capacity)) || !(special = malloc(capacity))))
        ok = conv_fail(c, "no memory for LINEDEFS", NULL);
    uint16_t count = 0;
    for(uint16_t i = 0; ok && i < lcount; i++) {
        uint8_t l[14];
        if(!(ok = conv_read(c, ld->pos + 14 * (uint32_t)i, l, 14))) break;
        const uint16_t v1 = rd16(l), v2 = rd16(l + 2), side[2] = {rd16(l + 10), rd16(l + 12)};
        const int16_t flags = rd16(l + 4), spec = rd16(l + 6), tag = rd16(l + 8);
        if(v1 >= vcount || v2 >= vcount || side[0] >= raw_count ||
           (side[1] != NO_INDEX && side[1] >= raw_count)) {
            ok = conv_fail(c, "a damaged line", NULL);
            break;
        }
        if(!fits_byte(flags) || !fits_byte(spec) || !fits_byte(tag)) {
            ok = conv_fail(c, "a line does not fit in bytes", NULL);
            break;
        }
        uint16_t packed[2] = {NO_INDEX, NO_INDEX};
        for(uint8_t s = 0; ok && s < 2; s++) {
            if(side[s] == NO_INDEX) continue;
            uint8_t d[SIDE_SIZE];
            if(!(ok = read_side(c, m, names, name_count, side[s], d))) break;
            const uint8_t is_special = (uint8_t)spec != 0;
            int32_t found = -1;
            if(!is_special) // the first equal side that is not a special line's
                for(uint16_t k = 0; k < count && found < 0; k++)
                    if(!special[k] && memcmp(sides + SIDE_SIZE * k, d, SIDE_SIZE) == 0) found = k;
            if(found < 0) {
                if(count == capacity) {
                    capacity += 256;
                    uint8_t* more = realloc(sides, SIDE_SIZE * capacity);
                    uint8_t* more_special = more ? realloc(special, capacity) : NULL;
                    if(more) sides = more;
                    if(more_special) special = more_special;
                    if(!more || !more_special) {
                        ok = conv_fail(c, "no memory for SIDEDEFS", NULL);
                        break;
                    }
                }
                memcpy(sides + SIDE_SIZE * count, d, SIDE_SIZE);
                special[count] = is_special;
                found = count++;
            }
            packed[s] = found;
        }
        uint8_t* o = m->lines + LINE_SIZE * i;
        if(!(ok = ok && conv_read(c, vpos + 4 * v1, o, 4) &&
                  conv_read(c, vpos + 4 * v2, o + 4, 4)))
            break;
        wr16(o + 8, packed[0]);
        wr16(o + 10, packed[1]);
        o[12] = flags, o[13] = spec, o[14] = tag;
    }
    m->line_count = lcount;
    m->sides = sides;
    m->side_count = count;
    if(!ok) {
        free(m->lines);
        free(sides);
        m->lines = m->sides = NULL;
    }
    free(names), free(special);
    return ok;
}

// --- SEGS: vertexes, offset, angle + 90, side, line (shorts), front and back
// sector (bytes), 18 bytes a seg

static bool segs(conv_t* c, const struct conv_map* m, uint16_t name_src) {
    const conv_in_t* l = &c->in[m->marker + ML_SEGS];
    const uint32_t vcount = c->in[m->marker + ML_VERTEXES].size / 4, n = l->size / 12;
    const uint32_t vpos = c->in[m->marker + ML_VERTEXES].pos;
    uint8_t o[18];
    bool ok = conv_begin(c);
    for(uint32_t i = 0; ok && i < n; i++) {
        uint8_t s[12];
        if(!(ok = conv_read(c, l->pos + 12 * i, s, 12))) break;
        const uint16_t v1 = rd16(s), v2 = rd16(s + 2), linenum = rd16(s + 6), side = rd16(s + 8);
        if(v1 >= vcount || v2 >= vcount || linenum >= m->line_count || side > 1) {
            ok = conv_fail(c, "a damaged seg", NULL);
            break;
        }
        const uint8_t* line = m->lines + LINE_SIZE * linenum;
        const uint16_t sidenum = rd16(line + 8 + 2 * side);
        if(sidenum >= m->side_count) {
            ok = conv_fail(c, "a seg on a missing side", NULL);
            break;
        }
        uint8_t back = 0xff;
        if(line[12] & ML_TWOSIDED) {
            const uint16_t other = rd16(line + 8 + 2 * (side ^ 1));
            if(other != NO_INDEX) back = m->sides[SIDE_SIZE * other + 6];
        }
        if(!(ok = conv_read(c, vpos + 4 * v1, o, 4) && conv_read(c, vpos + 4 * v2, o + 4, 4)))
            break;
        memcpy(o + 8, s + 10, 2); // offset
        wr16(o + 10, (uint16_t)(rd16(s + 4) + 0x4000)); // angle + ANG90
        wr16(o + 12, sidenum);
        wr16(o + 14, linenum);
        o[16] = m->sides[SIDE_SIZE * sidenum + 6];
        o[17] = back;
        ok = conv_append(c, o, 18);
    }
    ok = ok && conv_end(c, name_src);
    return ok;
}

// --- SSECTORS: a byte per subsector, its seg count (the first seg follows
// from the ones before)

static bool ssectors(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size) {
    const uint32_t n = size / 4;
    uint8_t* out = malloc(n + 1);
    if(!out) return conv_fail(c, "no memory for SSECTORS", NULL);
    uint16_t first = 0;
    for(uint32_t i = 0; i < n; i++) {
        const uint16_t count = rd16(in + 4 * i);
        if(count > 255 || rd16(in + 4 * i + 2) != first)
            return free(out), conv_fail(c, "a subsector Doom8088 cannot keep", NULL);
        out[i] = count;
        first += count;
    }
    const bool ok = conv_emit(c, name_src, out, n);
    free(out);
    return ok;
}

// --- SECTORS: heights, a palette colour for each flat (or -2 sky, -3 nukage),
// light and special as bytes, tag

typedef struct {
    uint8_t palette[768];
    uint8_t available[32]; // a bit per colour not given to a flat of this map yet
    char flat[64][8]; // this map's flats and their colours
    uint8_t color[64];
    uint8_t flat_count;
} flat_colors_t;

static uint32_t isqrt(uint32_t v) {
    uint32_t r = 0;
    for(uint32_t b = 1u << 30; b; b >>= 2)
        if(v >= r + b)
            v -= r + b, r = (r >> 1) + b;
        else
            r >>= 1;
    return r;
}

// calculateAverageColor: the root mean square of the flat's colours, then the
// nearest colour no other flat of the map has taken (the lowest index wins)
static bool flat_color(conv_t* c, flat_colors_t* f, const char* name, int16_t* out) {
    for(uint8_t i = 0; i < f->flat_count; i++)
        if(memcmp(f->flat[i], name, 8) == 0) return *out = f->color[i], true;
    if(f->flat_count == 64) return conv_fail(c, "more than 64 flats in a map", NULL);
    const int16_t lump = conv_find(c, name);
    uint8_t* px = lump < 0 ? NULL : conv_load(c, lump);
    if(!px) return lump < 0 ? conv_fail(c, "a flat is missing:", name) : false;
    const uint32_t n = c->in[lump].size;
    uint32_t sum[3] = {0, 0, 0};
    for(uint32_t i = 0; i < n; i++)
        for(uint8_t k = 0; k < 3; k++)
            sum[k] += f->palette[3 * px[i] + k] * f->palette[3 * px[i] + k];
    free(px);
    int32_t avg[3];
    for(uint8_t k = 0; k < 3; k++)
        avg[k] = n ? isqrt(sum[k] / n) : 0;
    int32_t best = -1, best_distance = INT32_MAX;
    for(uint16_t i = 0; i < 256; i++) {
        if(!(f->available[i >> 3] & (1 << (i & 7)))) continue;
        int32_t d = 0;
        for(uint8_t k = 0; k < 3; k++)
            d += (avg[k] - f->palette[3 * i + k]) * (avg[k] - f->palette[3 * i + k]);
        if(d < best_distance) best_distance = d, best = i;
    }
    if(best < 0) return conv_fail(c, "no colour left for a flat", name);
    f->available[best >> 3] &= ~(1 << (best & 7));
    memcpy(f->flat[f->flat_count], name, 8);
    f->color[f->flat_count++] = best;
    *out = best;
    return true;
}

static bool sectors(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size) {
    const uint32_t n = size / 26;
    uint8_t* out = malloc(12 * n + 1);
    flat_colors_t* f = malloc(sizeof(flat_colors_t));
    const int16_t pal = conv_find(c, "PLAYPAL");
    bool ok;
    if(!out || !f)
        ok = conv_fail(c, "no memory for SECTORS", NULL);
    else if(pal < 0)
        ok = conv_fail(c, "PLAYPAL is missing", NULL);
    else
        ok = conv_read(c, c->in[pal].pos, f->palette, 768);
    if(ok) {
        memset(f->available, 0xff, sizeof(f->available));
        f->flat_count = 0;
    }
    for(uint32_t i = 0; ok && i < n; i++) {
        const uint8_t* s = in + 26 * i;
        const int16_t light = rd16(s + 20), special = rd16(s + 22);
        char floor[8], ceiling[8];
        name8(floor, s + 4);
        name8(ceiling, s + 12);
        int16_t fc, cc;
        if(name_starts(floor, "NUKAGE"))
            fc = -3;
        else if(!(ok = flat_color(c, f, floor, &fc)))
            break;
        if(name_starts(ceiling, "NUKAGE"))
            cc = -3;
        else if(name_is(ceiling, "F_SKY1"))
            cc = -2;
        else if(!(ok = flat_color(c, f, ceiling, &cc)))
            break;
        if(!fits_byte(light) || !fits_byte(special)) {
            ok = conv_fail(c, "a sector does not fit in bytes", NULL);
            break;
        }
        uint8_t* o = out + 12 * i;
        memcpy(o, s, 4); // floor and ceiling height
        wr16(o + 4, fc);
        wr16(o + 6, cc);
        o[8] = light, o[9] = special;
        memcpy(o + 10, s + 24, 2); // tag
    }
    if(ok) ok = conv_emit(c, name_src, out, 12 * n);
    free(f);
    free(out);
    return ok;
}

// --- BLOCKMAP: each cell's list once; a list that ends another one points
// into it (the engine skips a list's first short, so the one before the
// shared part stands in for the leading 0)

static bool ends_with(const uint8_t* list, uint16_t len, const uint8_t* suffix, uint16_t slen) {
    return slen <= len && memcmp(list + 2 * (len - slen), suffix, 2 * slen) == 0;
}

static bool blockmap(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size) {
    if(size < 8) return conv_fail(c, "a damaged BLOCKMAP", NULL);
    const uint32_t cells = (uint32_t)rd16(in + 4) * rd16(in + 6);
    if(8 + 2 * cells > size || size > 2 * 65536) return conv_fail(c, "a damaged BLOCKMAP", NULL);
        // each cell's list length (its start is in the input's offsets, after the
        // leading 0); the cells by length; each cell's offset; which were written
#define START(i) (rd16(in + 8 + 2 * (i)) + 1)
    uint16_t* len = malloc(2 * cells + 2);
    uint16_t* order = malloc(2 * cells + 2);
    uint16_t* offset = malloc(2 * cells + 2);
    uint8_t* written = calloc(cells / 8 + 1, 1);
    bool ok = len && order && offset && written;
    if(!ok) conv_fail(c, "no memory for BLOCKMAP", NULL);
    for(uint32_t i = 0; ok && i < cells; i++) {
        const uint32_t at = 2 * (uint32_t)rd16(in + 8 + 2 * i);
        uint32_t k = at + 2; // after the leading 0
        while(k + 2 <= size && rd16(in + k) != 0xffff)
            k += 2;
        if(at + 2 > size || k + 2 > size) {
            ok = conv_fail(c, "a damaged BLOCKMAP list", NULL);
            break;
        }
        len[i] = (k - at - 2) / 2;
        order[i] = i;
    }
    // longest lists first; of equal ones the higher cell number first (jWadUtil
    // sorts the cells in order by length and reverses that)
    for(uint32_t i = 1; ok && i < cells; i++) {
        const uint16_t x = order[i];
        uint32_t j = i;
        while(j > 0 &&
              (len[order[j - 1]] < len[x] || (len[order[j - 1]] == len[x] && order[j - 1] < x))) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = x;
    }
    ok = ok && conv_begin(c);
    if(ok) c->write_pos += 8 + 2 * cells; // the header and the offsets, at the end
    for(uint32_t i = 0; ok && i < cells; i++) {
        const uint16_t cell = order[i];
        int32_t place = -1;
        for(uint32_t s = 0; s < i && place < 0; s++) // the lists written, in order
        {
            const uint16_t d = order[s];
            if((written[d / 8] & (1 << (d & 7))) &&
               ends_with(in + 2 * START(d), len[d], in + 2 * START(cell), len[cell]))
                place = offset[d] + (len[d] - len[cell]);
        }
        if(place < 0) {
            place = (c->write_pos - c->lump_start) / 2;
            static const uint8_t zero[2] = {0, 0}, end[2] = {0xff, 0xff};
            ok = conv_append(c, zero, 2) && conv_append(c, in + 2 * START(cell), 2 * len[cell]) &&
                 conv_append(c, end, 2);
            written[cell / 8] |= 1 << (cell & 7);
        }
        if(place > 0xffff) {
            ok = conv_fail(c, "a BLOCKMAP too big", NULL);
            break;
        }
        offset[cell] = place;
    }
    for(uint32_t i = 0; ok && i < cells; i++) // the offsets, in place of the lengths
        wr16((uint8_t*)(len + i), offset[i]);
    ok = ok && conv_write_at(c, c->lump_start, in, 8) &&
         conv_write_at(c, c->lump_start + 8, len, 2 * cells) && conv_end(c, name_src);
    free(len), free(order), free(offset), free(written);
#undef START
    return ok;
}

// --- one map lump of the output

void conv_map_free(conv_t* c) {
    if(c->map) {
        free(c->map->lines);
        free(c->map->sides);
        free(c->map);
        c->map = NULL;
    }
}

bool conv_map_lump(conv_t* c, const conv_out_t* o) {
    // which map, which of its lumps
    uint16_t marker = o->name_src;
    while(marker > 0 && !name_starts(c->in[marker].name, "E1M"))
        marker--;
    const uint16_t which = o->name_src - marker;

    if(which == ML_LINEDEFS) {
        conv_map_free(c);
        if(!(c->map = calloc(1, sizeof(struct conv_map))))
            return conv_fail(c, "no memory for a map", NULL);
        c->map->marker = marker;
        if(!make_lines_and_sides(c, c->map)) return false;
        return conv_emit(c, o->name_src, c->map->lines, LINE_SIZE * c->map->line_count);
    }
    if(which == ML_SIDEDEFS || which == ML_SEGS) {
        if(!c->map || c->map->marker != marker)
            return conv_fail(c, "the map's lumps are out of order", c->in[marker].name);
        if(which == ML_SIDEDEFS)
            return conv_emit(c, o->name_src, c->map->sides, SIDE_SIZE * c->map->side_count);
        const bool ok = segs(c, c->map, o->name_src);
        conv_map_free(c);
        return ok;
    }

    uint8_t* in = conv_load(c, o->name_src);
    if(!in) return false;
    const uint32_t size = c->in[o->name_src].size;
    bool ok;
    switch(which) {
    case ML_THINGS:
        ok = things(c, o->name_src, in, size);
        break;
    case ML_SSECTORS:
        ok = ssectors(c, o->name_src, in, size);
        break;
    case ML_SECTORS:
        ok = sectors(c, o->name_src, in, size);
        break;
    case ML_BLOCKMAP:
        ok = blockmap(c, o->name_src, in, size);
        break;
    default:
        ok = conv_emit(c, o->name_src, in, size); // NODES, REJECT
    }
    free(in);
    return ok;
}

// --- the Flipper's map lumps (tools/fzsec.py), from the lumps above

#define FRACBITS      16
#define MAPBLOCKSHIFT (FRACBITS + 7)
#define MAXRADIUS     (32 << FRACBITS)
#define NF_SUBSECTOR  0x8000

// a seg's front and back sector, as segs() writes them
static void
    seg_sectors(const struct conv_map* m, const uint8_t* s, uint8_t* front, uint8_t* back) {
    const uint8_t* line = m->lines + LINE_SIZE * rd16(s + 6);
    const uint16_t side = rd16(s + 8), sidenum = rd16(line + 8 + 2 * side);
    *front = m->sides[SIDE_SIZE * sidenum + 6];
    *back = 0xff;
    if(line[12] & ML_TWOSIDED) {
        const uint16_t other = rd16(line + 8 + 2 * (side ^ 1));
        if(other != NO_INDEX) *back = m->sides[SIDE_SIZE * other + 6];
    }
}

// E1MxSEC: each sector's sound origin, blockmap box and lines (P_GroupLines)
static bool sector_lump(conv_t* c, const struct conv_map* m, const char* name) {
    const uint16_t numsectors = c->in[m->marker + ML_SECTORS].size / 26;
    uint8_t bm[8];
    if(!conv_read(c, c->in[m->marker + ML_BLOCKMAP].pos, bm, 8)) return false;
    const int32_t orgx = (int32_t)(int16_t)rd16(bm) * 65536,
                  orgy = (int32_t)(int16_t)rd16(bm + 2) * 65536;
    const int16_t bw = rd16(bm + 4), bh = rd16(bm + 6);
    if(bw > 256 || bh > 256) return conv_fail(c, "a blockmap too big for", name);
    // each sector's line count, then the lines in P_GroupLines' order
    uint16_t* first = calloc(numsectors + 1, 2);
    uint16_t* fill = calloc(numsectors + 1, 2);
    uint16_t* list = malloc(2 * 2 * m->line_count + 2);
    bool ok = first && fill && list;
    if(!ok) conv_fail(c, "no memory for", name);
    for(uint8_t pass = 0; ok && pass < 2; pass++) {
        for(uint16_t i = 0; i < m->line_count; i++) {
            const uint8_t* l = m->lines + LINE_SIZE * i;
            const uint16_t fs = m->sides[SIDE_SIZE * rd16(l + 8) + 6], bk = rd16(l + 10);
            const uint16_t bs = bk != NO_INDEX ? m->sides[SIDE_SIZE * bk + 6] : NO_INDEX;
            if(fs >= numsectors || (bs != NO_INDEX && bs >= numsectors)) {
                ok = conv_fail(c, "a side on a missing sector in", name);
                break;
            }
            if(pass == 0) {
                first[fs + 1]++;
                if(bs != NO_INDEX && bs != fs) first[bs + 1]++;
            } else {
                list[first[fs] + fill[fs]++] = i;
                if(bs != NO_INDEX && bs != fs) list[first[bs] + fill[bs]++] = i;
            }
        }
        if(pass == 0)
            for(uint16_t s = 0; s < numsectors; s++)
                first[s + 1] += first[s];
    }
    uint8_t o[8];
    if(ok) wr16(o, numsectors);
    ok = ok && conv_begin(c) && conv_append(c, o, 2);
    for(uint16_t s = 0; ok && s < numsectors; s++) {
        if(first[s + 1] == first[s]) {
            ok = conv_fail(c, "a sector without lines in", name);
            break;
        }
        int32_t box[4] = {INT32_MIN, INT32_MAX, INT32_MAX, INT32_MIN}; // top, bottom, left, right
        for(uint16_t k = first[s]; k < first[s + 1]; k++) {
            const uint8_t* l = m->lines + LINE_SIZE * list[k];
            for(uint8_t v = 0; v < 2; v++) {
                const int32_t x = (int32_t)(int16_t)rd16(l + 4 * v) * 65536,
                              y = (int32_t)(int16_t)rd16(l + 4 * v + 2) * 65536;
                if(x < box[2]) // M_AddToBox, else-if and all
                    box[2] = x;
                else if(x > box[3])
                    box[3] = x;
                if(y < box[1])
                    box[1] = y;
                else if(y > box[0])
                    box[0] = y;
            }
        }
        wr16(o, (box[3] / 2 + box[2] / 2) >> FRACBITS); // C division, then an arithmetic shift
        wr16(o + 2, (box[0] / 2 + box[1] / 2) >> FRACBITS);
        int32_t top = (box[0] - orgy + MAXRADIUS) >> MAPBLOCKSHIFT,
                bottom = (box[1] - orgy - MAXRADIUS) >> MAPBLOCKSHIFT;
        int32_t right = (box[3] - orgx + MAXRADIUS) >> MAPBLOCKSHIFT,
                left = (box[2] - orgx - MAXRADIUS) >> MAPBLOCKSHIFT;
        top = top < bh - 1 ? top : bh - 1;
        bottom = bottom > 0 ? bottom : 0;
        left = left > 0 ? left : 0;
        right = right < bw - 1 ? right : bw - 1;
        if(top < 0 || top > 255 || bottom > 255 || left > 255 || right < 0 || right > 255) {
            ok = conv_fail(c, "a sector's blockmap box out of range in", name);
            break;
        }
        o[4] = top, o[5] = bottom, o[6] = left, o[7] = right;
        ok = conv_append(c, o, 8);
    }
    for(uint16_t s = 0; ok && s <= numsectors; s++)
        wr16(o, first[s]), ok = conv_append(c, o, 2);
    for(uint16_t k = 0; ok && k < first[numsectors]; k++)
        wr16(o, list[k]), ok = conv_append(c, o, 2);
    ok = ok && conv_end_named(c, name, false);
    free(first), free(fill), free(list);
    return ok;
}

// E1MxSGT: for every seg its line's number and vertexes and its sectors
static bool sight_lump(conv_t* c, const struct conv_map* m, const char* name) {
    const conv_in_t* l = &c->in[m->marker + ML_SEGS];
    const uint32_t n = l->size / 12;
    bool ok = conv_begin(c);
    for(uint32_t i = 0; ok && i < n; i++) {
        uint8_t s[12], o[12];
        if(!(ok = conv_read(c, l->pos + 12 * i, s, 12))) break;
        const uint16_t linenum = rd16(s + 6);
        if(linenum >= m->line_count) {
            ok = conv_fail(c, "a damaged seg in", name);
            break;
        }
        wr16(o, linenum);
        memcpy(o + 2, m->lines + LINE_SIZE * linenum, 8);
        seg_sectors(m, s, o + 10, o + 11);
        ok = conv_append(c, o, 12);
    }
    return ok && conv_end_named(c, name, false);
}

// E1MxNOD: the BSP nodes in 16 bytes, each child's box as 4-bit codes inside
// its node's box as the engine decodes it, rounded outwards
static int32_t box_low(int32_t base, int32_t span, int32_t q) {
    return base + ((q * span) >> 4);
}
static int32_t box_high(int32_t base, int32_t span, int32_t q) {
    return base + (((q + 1) * span + 15) >> 4);
}

static bool nodes_lump(conv_t* c, const struct conv_map* m, const char* name) {
    uint8_t* raw = conv_load(c, m->marker + ML_NODES);
    if(!raw) return false;
    const uint16_t n = c->in[m->marker + ML_NODES].size / 28;
    // the stack: node, top, bottom, left, right; a pop pushes at most two, so
    // it never holds more than the tree is deep, plus one
    const uint32_t stack_max = 256;
    int32_t* stack = malloc(sizeof(int32_t) * 5 * stack_max);
    uint8_t out[16];
    bool ok = stack && n > 0 && conv_begin(c);
    if(ok) c->write_pos += 8 + 16 * n; // written in place
    if(!ok) conv_fail(c, n ? "no memory for" : "no nodes in", name);
    uint32_t sp = 0;
    if(ok) {
        const uint8_t* r = raw + 28 * (n - 1); // the root: both children's boxes
        stack[0] = n - 1;
        for(uint8_t k = 0; k < 4; k++) {
            const int16_t a = rd16(r + 8 + 2 * k), b = rd16(r + 16 + 2 * k);
            const int16_t v = k == 0 || k == 3 ? (a > b ? a : b) : (a < b ? a : b);
            wr16(out + 2 * k, v);
            stack[1 + k] = v;
        }
        ok = conv_write_at(c, c->lump_start, out, 8);
        sp = 1;
    }
    while(ok && sp) {
        sp--;
        const int32_t num = stack[5 * sp], top = stack[5 * sp + 1], bottom = stack[5 * sp + 2];
        const int32_t left = stack[5 * sp + 3], right = stack[5 * sp + 4];
        const uint8_t* node = raw + 28 * num;
        uint8_t* o = out;
        memcpy(o, node, 8); // x, y, dx, dy
        memcpy(o + 8, node + 24, 4); // children
        const int32_t h = top - bottom, w = right - left;
        for(uint8_t ch = 0; ok && ch < 2; ch++) {
            const int32_t t = (int16_t)rd16(node + 8 + 8 * ch),
                          b = (int16_t)rd16(node + 10 + 8 * ch);
            const int32_t l = (int16_t)rd16(node + 12 + 8 * ch),
                          rr = (int16_t)rd16(node + 14 + 8 * ch);
            if(!(top >= t && bottom <= b && left <= l && right >= rr)) {
                ok = conv_fail(c, "a node's child outside it in", name);
                break;
            }
            int32_t qb = 0, qt = 15, ql = 0, qr = 15;
            for(int32_t q = 0; q < 16; q++)
                if(box_low(bottom, h, q) <= b) qb = q;
            for(int32_t q = 15; q >= 0; q--)
                if(box_high(bottom, h, q) >= t) qt = q;
            for(int32_t q = 0; q < 16; q++)
                if(box_low(left, w, q) <= l) ql = q;
            for(int32_t q = 15; q >= 0; q--)
                if(box_high(left, w, q) >= rr) qr = q;
            o[12 + 2 * ch] = qt << 4 | qb;
            o[13 + 2 * ch] = ql << 4 | qr;
            const uint16_t child = rd16(node + 24 + 2 * ch);
            if(child & NF_SUBSECTOR) continue;
            if(child >= n || sp >= stack_max) {
                ok = conv_fail(c, "a damaged node in", name);
                break;
            }
            stack[5 * sp] = child;
            stack[5 * sp + 1] = box_high(bottom, h, qt);
            stack[5 * sp + 2] = box_low(bottom, h, qb);
            stack[5 * sp + 3] = box_low(left, w, ql);
            stack[5 * sp + 4] = box_high(left, w, qr);
            sp++;
        }
        ok = ok && conv_write_at(c, c->lump_start + 8 + 16 * num, o, 16);
    }
    ok = ok && conv_end_named(c, name, false);
    free(raw), free(stack);
    return ok;
}

bool conv_map_extra(conv_t* c, uint16_t marker) {
    struct conv_map m = {.marker = marker};
    if(!make_lines_and_sides(c, &m)) return false;
    char name[8] = {0};
    memcpy(name, c->in[marker].name, 4);
    memcpy(name + 4, "SEC", 3);
    bool ok = sector_lump(c, &m, name);
    memcpy(name + 4, "SGT", 3);
    ok = ok && sight_lump(c, &m, name);
    free(m.lines);
    free(m.sides);
    memcpy(name + 4, "NOD", 3);
    return ok && nodes_lump(c, &m, name);
}
