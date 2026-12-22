// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the WAD converter. Turns the player's doom1.wad into the
 * FZDOOM.WAD the engine plays, on the Flipper itself (the first start) or on
 * a PC (port/conv/host, to check it against the Python tools lump by lump).
 *
 * What it does is what tools/fztex.py does to jWadUtil's DOOM8088.WAD
 * (github.com/FrenkelS/jWadUtil, the Doom8088 branch, without its ZenNode
 * pass), from the IWAD in one go: lump by lump in the output's order, with
 * only the lump at hand and a little context (palette, texture names) in
 * memory. Nothing of id's data is in the app: it all comes from the WAD.
 *
 * Plain C99, no libc beyond memcpy/memset/memcmp/malloc/free: the platform
 * gives the reads and writes.
 */

#ifndef FZCONV_H
#define FZCONV_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
	void* ctx;
	uint32_t in_size;                                                    // of the IWAD
	bool (*read)(void* ctx, uint32_t pos, void* buf, uint32_t len);      // from the IWAD
	bool (*write)(void* ctx, uint32_t pos, const void* buf, uint32_t len); // to FZDOOM.WAD
	void (*progress)(void* ctx, uint8_t percent);                        // may be NULL
	// a scratch file for the output's directory while it is made
	bool (*dir_write)(void* ctx, uint32_t pos, const void* buf, uint32_t len);
	bool (*dir_read)(void* ctx, uint32_t pos, void* buf, uint32_t len);
} fzconv_io_t;

// The stages, for a partial run on a PC (FZCONV_ALL on the Flipper)
#define FZCONV_JWAD 1 // jWadUtil's part
#define FZCONV_FZ   2 // the Flipper's lumps after it (fztex.py)
#define FZCONV_ALL  0xff

// in the FZVER lump (uint32): the app makes FZDOOM.WAD again when it differs
#define FZCONV_VERSION 1

// true when done; else error holds why (a sentence, ASCII)
bool fzconv_run(const fzconv_io_t* io, uint8_t stages, char* error, uint16_t error_size);

#endif
