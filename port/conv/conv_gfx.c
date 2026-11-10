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
static const uint16_t divisors[128] =
{
	0,
	6818, 6628, 6449, 6279, 6087, 5906, 5736, 5575,
	5423, 5279, 5120, 4971, 4830, 4697, 4554, 4435,
	4307, 4186, 4058, 3950, 3836, 3728, 3615, 3519,
	3418, 3323, 3224, 3131, 3043, 2960, 2875, 2794,
	2711, 2633, 2560, 2485, 2415, 2348, 2281, 2213,
	2153, 2089, 2032, 1975, 1918, 1864, 1810, 1757,
	1709, 1659, 1612, 1565, 1521, 1478, 1435, 1395,
	1355, 1316, 1280, 1242, 1207, 1173, 1140, 1107,
	1075, 1045, 1015, 986, 959, 931, 905, 879,
	854, 829, 806, 783, 760, 739, 718, 697,
	677, 658, 640, 621, 604, 586, 570, 553,
	538, 522, 507, 493, 479, 465, 452, 439,
	427, 415, 403, 391, 380, 369, 359, 348,
	339, 329, 319, 310, 302, 293, 285, 276,
	269, 261, 253, 246, 239, 232, 226, 219,
	213, 207, 201, 195, 190, 184, 179,
};

// processTexture1: name, width, height and the patches' origin and number
static bool texture1(conv_t* c, const conv_out_t* o, const uint8_t* in, uint32_t size)
{
	const uint32_t n = rd32(in);
	uint32_t out_size = 4 + 4 * n;
	for (uint32_t t = 0; t < n; t++)
	{
		const uint32_t ofs = rd32(in + 4 + 4 * t);
		if (ofs + 22 > size)
			return conv_fail(c, "a damaged TEXTURE1", NULL);
		out_size += 14 + 6 * rd16(in + ofs + 20);
	}
	uint8_t* out = malloc(out_size);
	if (!out)
		return conv_fail(c, "no memory for TEXTURE1", NULL);
	wr32(out, n);
	uint32_t at = 4 + 4 * n;
	for (uint32_t t = 0; t < n; t++)
	{
		const uint8_t* m = in + rd32(in + 4 + 4 * t);
		const uint16_t patches = rd16(m + 20);
		wr32(out + 4 + 4 * t, at);
		memcpy(out + at, m, 8);           // name
		memcpy(out + at + 8, m + 12, 4);  // width, height
		wr16(out + at + 12, patches);
		at += 14;
		for (uint16_t p = 0; p < patches; p++, at += 6)
			memcpy(out + at, m + 22 + 10 * p, 6); // originx, originy, patch
	}
	const bool ok = conv_emit(c, o->name_src, out, out_size);
	free(out);
	return ok;
}

// processPNames: the names upper case
static bool pnames(conv_t* c, const conv_out_t* o, uint8_t* in, uint32_t size)
{
	for (uint32_t i = 4; i < size && i < 4 + 8 * rd32(in); i++)
		if (in[i] >= 'a' && in[i] <= 'z')
			in[i] &= 0xdf;
	return conv_emit(c, o->name_src, in, size);
}

// processSoundEffect: the notes as timer divisors
static bool dpsound(conv_t* c, const conv_out_t* o, const uint8_t* in, uint32_t size)
{
	const uint16_t length = rd16(in + 2);
	if (4u + length > size)
		return conv_fail(c, "a damaged sound", c->in[o->name_src].name);
	uint8_t* out = malloc(2 + 2 * length);
	if (!out)
		return conv_fail(c, "no memory for", c->in[o->name_src].name);
	wr16(out, length);
	for (uint16_t i = 0; i < length; i++)
	{
		if (in[4 + i] >= 128)
			return free(out), conv_fail(c, "a note out of range in", c->in[o->name_src].name);
		wr16(out + 2 + 2 * i, divisors[in[4 + i]]);
	}
	const bool ok = conv_emit(c, o->name_src, out, 2 + 2 * length);
	free(out);
	return ok;
}

// the bytes of a patch column: its posts and the 0xff after them
static uint32_t column_size(const uint8_t* in, uint32_t size, uint32_t at)
{
	const uint32_t start = at;
	while (at < size && in[at] != 0xff)
	{
		if (at + 1 >= size)
			return 0;
		at += 2 + in[at + 1] + 2;
	}
	return at < size ? at + 1 - start : 0;
}

// processSprite / processWall and compressPicture in one: column x shows
// the original column x - x % step, and a column the same as an earlier one
// is not written again (in the order jWadUtil writes them)
static bool picture(conv_t* c, const conv_out_t* o, const uint8_t* in, uint32_t size, uint8_t step)
{
	if (size < 8)
		return conv_fail(c, "a damaged picture", c->in[o->name_src].name);
	const uint16_t width = rd16(in);
	if (8 + 4u * width > size)
		return conv_fail(c, "a damaged picture", c->in[o->name_src].name);
	uint32_t* start = malloc(width * 2 * sizeof(uint32_t)); // a column's bytes in the input
	uint32_t* length = start + width;
	uint8_t* out = malloc(size + 4u * width); // never bigger than this
	if (!start || !out)
	{
		free(start);
		free(out);
		return conv_fail(c, "no memory for", c->in[o->name_src].name);
	}
	memcpy(out, in, 8);
	uint32_t at = 8 + 4 * width;
	bool ok = true;
	for (uint16_t x = 0; x < width && ok; x++)
	{
		const uint16_t src = x - x % step;
		start[x] = rd32(in + 8 + 4 * src);
		length[x] = start[x] < size ? column_size(in, size, start[x]) : 0;
		if (!length[x])
		{
			ok = conv_fail(c, "a damaged column in", c->in[o->name_src].name);
			break;
		}
		// the same bytes as an earlier column's: its place
		uint32_t place = 0;
		for (uint16_t k = 0; k < x && !place; k++)
			if (length[k] == length[x] && memcmp(in + start[k], in + start[x], length[x]) == 0)
				place = rd32(out + 8 + 4 * k);
		if (!place)
		{
			place = at;
			memcpy(out + at, in + start[x], length[x]);
			at += length[x];
		}
		wr32(out + 8 + 4 * x, place);
	}
	if (ok)
		ok = conv_emit(c, o->name_src, out, at);
	free(start);
	free(out);
	return ok;
}

bool conv_gfx_lump(conv_t* c, const conv_out_t* o)
{
	uint8_t* in = conv_load(c, o->data_src);
	if (!in)
		return false;
	const uint32_t size = c->in[o->data_src].size;
	bool ok;
	switch (o->kind)
	{
		case K_TEXTURE1: ok = texture1(c, o, in, size); break;
		case K_PNAMES:   ok = pnames(c, o, in, size); break;
		case K_DPSOUND:  ok = dpsound(c, o, in, size); break;
		case K_SPRITE:   ok = picture(c, o, in, size, 2); break;
		case K_WALL:     ok = picture(c, o, in, size, 4); break;
		case K_PICTURE:  ok = picture(c, o, in, size, 1); break;
		default:         ok = conv_fail(c, "an unknown lump kind", c->in[o->name_src].name);
	}
	free(in);
	return ok;
}
