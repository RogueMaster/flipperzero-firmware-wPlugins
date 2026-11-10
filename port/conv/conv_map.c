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

enum { ML_THINGS = 1, ML_LINEDEFS, ML_SIDEDEFS, ML_VERTEXES, ML_SEGS, ML_SSECTORS, ML_NODES, ML_SECTORS, ML_REJECT, ML_BLOCKMAP };

#define LINE_SIZE 15 // v1 x y, v2 x y, side 0 1 (shorts), flags, special, tag (bytes)
#define SIDE_SIZE 7  // texture offset (short), row offset, top, bottom, mid, sector (bytes)
#define NO_INDEX  0xffff
#define ML_TWOSIDED 4

struct conv_map
{
	uint16_t marker; // the E1Mn lump
	uint8_t* lines;  // packed sides' numbers
	uint16_t line_count;
	uint8_t* sides;  // packed
	uint16_t side_count;
};

static bool fits_byte(int32_t v) { return v >= -128 && v < 256; }

// --- THINGS: x, y, type, angle / 45, options; not the other players' starts
// and deathmatch starts, nor the multiplayer things

static bool things(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size)
{
	uint8_t* out = malloc(size ? size : 1);
	if (!out)
		return conv_fail(c, "no memory for THINGS", NULL);
	uint32_t n = 0;
	for (uint32_t at = 0; at + 10 <= size; at += 10)
	{
		const int16_t angle = rd16(in + at + 4), type = rd16(in + at + 6), options = rd16(in + at + 8);
		if (type == 2 || type == 3 || type == 4 || type == 11 || (options & 16))
			continue;
		if (angle / 45 < 0 || angle / 45 > 255 || !fits_byte(options))
			return free(out), conv_fail(c, "a thing out of range", NULL);
		memcpy(out + n, in + at, 4);         // x, y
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

static bool texture_names(conv_t* c, uint8_t** names, uint16_t* count)
{
	const int16_t t = conv_find(c, "TEXTURE1");
	uint8_t* tex = t < 0 ? NULL : conv_load(c, t);
	if (!tex)
		return t < 0 ? conv_fail(c, "TEXTURE1 is missing", NULL) : false;
	const uint32_t n = rd32(tex), size = c->in[t].size;
	*names = malloc(8 * n + 1);
	if (!*names)
		return free(tex), conv_fail(c, "no memory for the texture names", NULL);
	for (uint32_t i = 0; i < n; i++)
	{
		const uint32_t ofs = rd32(tex + 4 + 4 * i);
		if (ofs + 8 > size)
			return free(tex), conv_fail(c, "a damaged TEXTURE1", NULL);
		for (uint8_t k = 0; k < 8; k++)
		{
			char ch = tex[ofs + k];
			(*names)[8 * i + k] = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
		}
	}
	*count = n;
	free(tex);
	return true;
}

// toStringUpperCase: upper case, ended by the first zero (the trim)
static void name8(char* out, const uint8_t* in)
{
	uint8_t k = 0;
	for (; k < 8 && in[k]; k++)
		out[k] = in[k] >= 'a' && in[k] <= 'z' ? in[k] - ('a' - 'A') : in[k];
	for (; k < 8; k++)
		out[k] = 0;
}

// getTextureNumForName: its index, 0 for none
static int32_t texture_num(const uint8_t* names, uint16_t count, const uint8_t* raw)
{
	char n[8];
	name8(n, raw);
	for (uint16_t i = 0; i < count; i++)
	{
		char m[8];
		name8(m, names + 8 * i);
		if (memcmp(n, m, 8) == 0)
			return i;
	}
	return 0;
}

// --- LINEDEFS and SIDEDEFS: processLinedefs, processSidedefs, packSidedefs

static bool make_lines_and_sides(conv_t* c, struct conv_map* m)
{
	uint8_t *vx = NULL, *ld = NULL, *names = NULL, *raw_sides = NULL, *sides = NULL, *special = NULL;
	uint16_t name_count = 0;
	bool ok = (vx = conv_load(c, m->marker + ML_VERTEXES)) && (ld = conv_load(c, m->marker + ML_LINEDEFS))
	          && texture_names(c, &names, &name_count);
	const uint32_t vcount = c->in[m->marker + ML_VERTEXES].size / 4;
	const uint16_t lcount = c->in[m->marker + ML_LINEDEFS].size / 14;
	const uint32_t raw_count = c->in[m->marker + ML_SIDEDEFS].size / 30;

	// the sides as bytes (read 30 bytes at a time: they are the biggest lump)
	if (ok && !(raw_sides = malloc(SIDE_SIZE * raw_count + 1)))
		ok = conv_fail(c, "no memory for SIDEDEFS", NULL);
	for (uint32_t i = 0; ok && i < raw_count; i++)
	{
		uint8_t s[30];
		if (!(ok = conv_read(c, c->in[m->marker + ML_SIDEDEFS].pos + 30 * i, s, 30)))
			break;
		const int16_t rowoffset = rd16(s + 2), sector = rd16(s + 28);
		const int32_t top = texture_num(names, name_count, s + 4), bottom = texture_num(names, name_count, s + 12),
		              mid = texture_num(names, name_count, s + 20);
		if (!fits_byte(rowoffset) || !fits_byte(sector) || top > 255 || bottom > 255 || mid > 255)
		{
			ok = conv_fail(c, "a side does not fit in bytes", NULL);
			break;
		}
		uint8_t* d = raw_sides + SIDE_SIZE * i;
		memcpy(d, s, 2);
		d[2] = rowoffset, d[3] = top, d[4] = bottom, d[5] = mid, d[6] = sector;
	}

	// the lines, their sides packed: a line with a special gets sides of its
	// own, the others share sides that are the same
	if (ok && (!(m->lines = malloc(LINE_SIZE * lcount + 1)) || !(sides = malloc(SIDE_SIZE * 2 * lcount + 1))
	           || !(special = malloc(2 * lcount + 1))))
		ok = conv_fail(c, "no memory for LINEDEFS", NULL);
	uint16_t count = 0;
	for (uint16_t i = 0; ok && i < lcount; i++)
	{
		const uint8_t* l = ld + 14 * i;
		const uint16_t v1 = rd16(l), v2 = rd16(l + 2), side[2] = {rd16(l + 10), rd16(l + 12)};
		const int16_t flags = rd16(l + 4), spec = rd16(l + 6), tag = rd16(l + 8);
		if (v1 >= vcount || v2 >= vcount || side[0] >= raw_count || (side[1] != NO_INDEX && side[1] >= raw_count))
		{
			ok = conv_fail(c, "a damaged line", NULL);
			break;
		}
		if (!fits_byte(flags) || !fits_byte(spec) || !fits_byte(tag))
		{
			ok = conv_fail(c, "a line does not fit in bytes", NULL);
			break;
		}
		uint16_t packed[2] = {NO_INDEX, NO_INDEX};
		for (uint8_t s = 0; s < 2; s++)
		{
			if (side[s] == NO_INDEX)
				continue;
			const uint8_t* d = raw_sides + SIDE_SIZE * side[s];
			const uint8_t is_special = (uint8_t)spec != 0;
			int32_t found = -1;
			if (!is_special) // the first equal side that is not a special line's
				for (uint16_t k = 0; k < count && found < 0; k++)
					if (!special[k] && memcmp(sides + SIDE_SIZE * k, d, SIDE_SIZE) == 0)
						found = k;
			if (found < 0)
			{
				memcpy(sides + SIDE_SIZE * count, d, SIDE_SIZE);
				special[count] = is_special;
				found = count++;
			}
			packed[s] = found;
		}
		uint8_t* o = m->lines + LINE_SIZE * i;
		memcpy(o, vx + 4 * v1, 4);
		memcpy(o + 4, vx + 4 * v2, 4);
		wr16(o + 8, packed[0]);
		wr16(o + 10, packed[1]);
		o[12] = flags, o[13] = spec, o[14] = tag;
	}
	m->line_count = lcount;
	m->sides = sides;
	m->side_count = count;
	if (!ok)
	{
		free(m->lines);
		free(sides);
		m->lines = m->sides = NULL;
	}
	free(vx), free(ld), free(names), free(raw_sides), free(special);
	return ok;
}

// --- SEGS: vertexes, offset, angle + 90, side, line (shorts), front and back
// sector (bytes), 18 bytes a seg

static bool segs(conv_t* c, const struct conv_map* m, uint16_t name_src)
{
	const conv_in_t* l = &c->in[m->marker + ML_SEGS];
	const uint32_t vcount = c->in[m->marker + ML_VERTEXES].size / 4, n = l->size / 12;
	uint8_t* vx = conv_load(c, m->marker + ML_VERTEXES);
	uint8_t* out = vx ? malloc(18 * n + 1) : NULL;
	if (!out)
		return free(vx), vx ? conv_fail(c, "no memory for SEGS", NULL) : false;
	bool ok = true;
	for (uint32_t i = 0; ok && i < n; i++)
	{
		uint8_t s[12];
		if (!(ok = conv_read(c, l->pos + 12 * i, s, 12)))
			break;
		const uint16_t v1 = rd16(s), v2 = rd16(s + 2), linenum = rd16(s + 6), side = rd16(s + 8);
		if (v1 >= vcount || v2 >= vcount || linenum >= m->line_count || side > 1)
		{
			ok = conv_fail(c, "a damaged seg", NULL);
			break;
		}
		const uint8_t* line = m->lines + LINE_SIZE * linenum;
		const uint16_t sidenum = rd16(line + 8 + 2 * side);
		if (sidenum >= m->side_count)
		{
			ok = conv_fail(c, "a seg on a missing side", NULL);
			break;
		}
		uint8_t back = 0xff;
		if (line[12] & ML_TWOSIDED)
		{
			const uint16_t other = rd16(line + 8 + 2 * (side ^ 1));
			if (other != NO_INDEX)
				back = m->sides[SIDE_SIZE * other + 6];
		}
		uint8_t* o = out + 18 * i;
		memcpy(o, vx + 4 * v1, 4);
		memcpy(o + 4, vx + 4 * v2, 4);
		memcpy(o + 8, s + 10, 2);                        // offset
		wr16(o + 10, (uint16_t)(rd16(s + 4) + 0x4000)); // angle + ANG90
		wr16(o + 12, sidenum);
		wr16(o + 14, linenum);
		o[16] = m->sides[SIDE_SIZE * sidenum + 6];
		o[17] = back;
	}
	if (ok)
		ok = conv_emit(c, name_src, out, 18 * n);
	free(out);
	free(vx);
	return ok;
}

// --- SSECTORS: a byte per subsector, its seg count (the first seg follows
// from the ones before)

static bool ssectors(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size)
{
	const uint32_t n = size / 4;
	uint8_t* out = malloc(n + 1);
	if (!out)
		return conv_fail(c, "no memory for SSECTORS", NULL);
	uint16_t first = 0;
	for (uint32_t i = 0; i < n; i++)
	{
		const uint16_t count = rd16(in + 4 * i);
		if (count > 255 || rd16(in + 4 * i + 2) != first)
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

typedef struct
{
	uint8_t palette[768];
	uint8_t available[32]; // a bit per colour not given to a flat of this map yet
	char flat[64][8];      // this map's flats and their colours
	uint8_t color[64];
	uint8_t flat_count;
} flat_colors_t;

static uint32_t isqrt(uint32_t v)
{
	uint32_t r = 0;
	for (uint32_t b = 1u << 30; b; b >>= 2)
		if (v >= r + b)
			v -= r + b, r = (r >> 1) + b;
		else
			r >>= 1;
	return r;
}

// calculateAverageColor: the root mean square of the flat's colours, then the
// nearest colour no other flat of the map has taken (the lowest index wins)
static bool flat_color(conv_t* c, flat_colors_t* f, const char* name, int16_t* out)
{
	for (uint8_t i = 0; i < f->flat_count; i++)
		if (memcmp(f->flat[i], name, 8) == 0)
			return *out = f->color[i], true;
	if (f->flat_count == 64)
		return conv_fail(c, "more than 64 flats in a map", NULL);
	const int16_t lump = conv_find(c, name);
	uint8_t* px = lump < 0 ? NULL : conv_load(c, lump);
	if (!px)
		return lump < 0 ? conv_fail(c, "a flat is missing:", name) : false;
	const uint32_t n = c->in[lump].size;
	uint32_t sum[3] = {0, 0, 0};
	for (uint32_t i = 0; i < n; i++)
		for (uint8_t k = 0; k < 3; k++)
			sum[k] += f->palette[3 * px[i] + k] * f->palette[3 * px[i] + k];
	free(px);
	int32_t avg[3];
	for (uint8_t k = 0; k < 3; k++)
		avg[k] = n ? isqrt(sum[k] / n) : 0;
	int32_t best = -1, best_distance = INT32_MAX;
	for (uint16_t i = 0; i < 256; i++)
	{
		if (!(f->available[i >> 3] & (1 << (i & 7))))
			continue;
		int32_t d = 0;
		for (uint8_t k = 0; k < 3; k++)
			d += (avg[k] - f->palette[3 * i + k]) * (avg[k] - f->palette[3 * i + k]);
		if (d < best_distance)
			best_distance = d, best = i;
	}
	if (best < 0)
		return conv_fail(c, "no colour left for a flat", name);
	f->available[best >> 3] &= ~(1 << (best & 7));
	memcpy(f->flat[f->flat_count], name, 8);
	f->color[f->flat_count++] = best;
	*out = best;
	return true;
}

static bool sectors(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size)
{
	const uint32_t n = size / 26;
	uint8_t* out = malloc(12 * n + 1);
	flat_colors_t* f = malloc(sizeof(flat_colors_t));
	const int16_t pal = conv_find(c, "PLAYPAL");
	bool ok;
	if (!out || !f)
		ok = conv_fail(c, "no memory for SECTORS", NULL);
	else if (pal < 0)
		ok = conv_fail(c, "PLAYPAL is missing", NULL);
	else
		ok = conv_read(c, c->in[pal].pos, f->palette, 768);
	if (ok)
	{
		memset(f->available, 0xff, sizeof(f->available));
		f->flat_count = 0;
	}
	for (uint32_t i = 0; ok && i < n; i++)
	{
		const uint8_t* s = in + 26 * i;
		const int16_t light = rd16(s + 20), special = rd16(s + 22);
		char floor[8], ceiling[8];
		name8(floor, s + 4);
		name8(ceiling, s + 12);
		int16_t fc, cc;
		if (name_starts(floor, "NUKAGE"))
			fc = -3;
		else if (!(ok = flat_color(c, f, floor, &fc)))
			break;
		if (name_starts(ceiling, "NUKAGE"))
			cc = -3;
		else if (name_is(ceiling, "F_SKY1"))
			cc = -2;
		else if (!(ok = flat_color(c, f, ceiling, &cc)))
			break;
		if (!fits_byte(light) || !fits_byte(special))
		{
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
	if (ok)
		ok = conv_emit(c, name_src, out, 12 * n);
	free(f);
	free(out);
	return ok;
}

// --- BLOCKMAP: each cell's list once; a list that ends another one points
// into it (the engine skips a list's first short, so the one before the
// shared part stands in for the leading 0)

static bool ends_with(const uint8_t* list, uint16_t len, const uint8_t* suffix, uint16_t slen)
{
	return slen <= len && memcmp(list + 2 * (len - slen), suffix, 2 * slen) == 0;
}

static bool blockmap(conv_t* c, uint16_t name_src, const uint8_t* in, uint32_t size)
{
	if (size < 8)
		return conv_fail(c, "a damaged BLOCKMAP", NULL);
	const uint32_t cells = (uint32_t)rd16(in + 4) * rd16(in + 6);
	if (8 + 2 * cells > size)
		return conv_fail(c, "a damaged BLOCKMAP", NULL);
	// each cell's list: where its line numbers start in the input, how many
	uint32_t* start = malloc(4 * cells + 1);
	uint16_t* len = malloc(2 * cells + 1);
	uint16_t* order = malloc(2 * cells + 1);
	uint16_t* shared = malloc(2 * cells + 1); // the lists written, in order
	uint16_t* offset = malloc(2 * cells + 1); // each cell's new offset
	uint8_t* out = malloc(size + 2 * cells + 8);
	bool ok = start && len && order && shared && offset && out;
	if (!ok)
		conv_fail(c, "no memory for BLOCKMAP", NULL);
	for (uint32_t i = 0; ok && i < cells; i++)
	{
		const uint32_t at = 2 * (uint32_t)rd16(in + 8 + 2 * i);
		uint32_t k = at + 2; // after the leading 0
		while (k + 2 <= size && rd16(in + k) != 0xffff)
			k += 2;
		if (at + 2 > size || k + 2 > size)
		{
			ok = conv_fail(c, "a damaged BLOCKMAP list", NULL);
			break;
		}
		start[i] = at + 2;
		len[i] = (k - at - 2) / 2;
		order[i] = i;
	}
	// longest lists first; of equal ones the higher cell number first (jWadUtil
	// sorts the cells in order by length and reverses that)
	for (uint32_t i = 1; ok && i < cells; i++)
	{
		const uint16_t x = order[i];
		uint32_t j = i;
		while (j > 0 && (len[order[j - 1]] < len[x] || (len[order[j - 1]] == len[x] && order[j - 1] < x)))
		{
			order[j] = order[j - 1];
			j--;
		}
		order[j] = x;
	}
	uint32_t at = 8 + 2 * cells, n_shared = 0;
	if (ok)
		memcpy(out, in, 8);
	for (uint32_t i = 0; ok && i < cells; i++)
	{
		const uint16_t cell = order[i];
		int32_t place = -1;
		for (uint32_t s = 0; s < n_shared && place < 0; s++)
		{
			const uint16_t d = shared[s];
			if (ends_with(in + start[d], len[d], in + start[cell], len[cell]))
				place = offset[d] + (len[d] - len[cell]);
		}
		if (place < 0)
		{
			place = at / 2;
			wr16(out + at, 0);
			memcpy(out + at + 2, in + start[cell], 2 * len[cell]);
			wr16(out + at + 2 + 2 * len[cell], 0xffff);
			at += 4 + 2 * len[cell];
			shared[n_shared++] = cell;
		}
		if (place > 0xffff)
		{
			ok = conv_fail(c, "a BLOCKMAP too big", NULL);
			break;
		}
		offset[cell] = place;
	}
	for (uint32_t i = 0; ok && i < cells; i++)
		wr16(out + 8 + 2 * i, offset[i]);
	if (ok)
		ok = conv_emit(c, name_src, out, at);
	free(start), free(len), free(order), free(shared), free(offset), free(out);
	return ok;
}

// --- one map lump of the output

void conv_map_free(conv_t* c)
{
	if (c->map)
	{
		free(c->map->lines);
		free(c->map->sides);
		free(c->map);
		c->map = NULL;
	}
}

bool conv_map_lump(conv_t* c, const conv_out_t* o)
{
	// which map, which of its lumps
	uint16_t marker = o->name_src;
	while (marker > 0 && !name_starts(c->in[marker].name, "E1M"))
		marker--;
	const uint16_t which = o->name_src - marker;

	if (which == ML_LINEDEFS)
	{
		conv_map_free(c);
		if (!(c->map = calloc(1, sizeof(struct conv_map))))
			return conv_fail(c, "no memory for a map", NULL);
		c->map->marker = marker;
		if (!make_lines_and_sides(c, c->map))
			return false;
		return conv_emit(c, o->name_src, c->map->lines, LINE_SIZE * c->map->line_count);
	}
	if (which == ML_SIDEDEFS || which == ML_SEGS)
	{
		if (!c->map || c->map->marker != marker)
			return conv_fail(c, "the map's lumps are out of order", c->in[marker].name);
		if (which == ML_SIDEDEFS)
			return conv_emit(c, o->name_src, c->map->sides, SIDE_SIZE * c->map->side_count);
		const bool ok = segs(c, c->map, o->name_src);
		conv_map_free(c);
		return ok;
	}

	uint8_t* in = conv_load(c, o->name_src);
	if (!in)
		return false;
	const uint32_t size = c->in[o->name_src].size;
	bool ok;
	switch (which)
	{
		case ML_THINGS:   ok = things(c, o->name_src, in, size); break;
		case ML_SSECTORS: ok = ssectors(c, o->name_src, in, size); break;
		case ML_SECTORS:  ok = sectors(c, o->name_src, in, size); break;
		case ML_BLOCKMAP: ok = blockmap(c, o->name_src, in, size); break;
		default:          ok = conv_emit(c, o->name_src, in, size); // NODES, REJECT
	}
	free(in);
	return ok;
}
