// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
// flipper-doom: the converter's insides (fzconv.h), shared by its files.

#ifndef CONV_H
#define CONV_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "fzconv.h"

// a double constant: the Flipper's SDK builds with -fsingle-precision-constant,
// which would make 0.299 a float; a long double one is not touched, and on
// ARM it is a double (on a PC the cast rounds it to the same double)
#define DC(x) ((double)x##L)

#define CONV_DIR_BUF      512 // 32 directory entries
#define CONV_BLOCK        512
#define CONV_CACHE_BLOCKS 8
#define CONV_WBUF         2048

#if !defined CONV_TRACK
#define CONV_TRACK(s) ((void)0) // the PC's peak heap count (host/track.h)
#endif

// a lump of the IWAD
typedef struct {
    char name[8]; // upper case, zero padded
    uint32_t pos, size;
} conv_in_t;

// what becomes of an output lump
enum {
    K_COPY, // as it is
    K_TEXTURE1, // the fields Doom8088 keeps
    K_PNAMES, // upper case names
    K_DPSOUND, // PC speaker sound: its notes as timer divisors
    K_SPRITE, // every 2nd column, the same columns once
    K_WALL, // every 4th column, the same columns once
    K_PICTURE, // the same columns once
    K_MAP, // a map's lump, as it is so far
    K_FULLSCREEN // TITLEPIC, HELP2, WIMAP0: at the view's size later
};

// an output lump: its name from one IWAD lump, its data from another (the
// player's sprites are the zombieman's)
typedef struct {
    uint16_t name_src, data_src;
    uint8_t kind;
} conv_out_t;

typedef struct {
    const fzconv_io_t* io;
    char* error;
    uint16_t error_size;

    conv_in_t* in;
    uint16_t in_count;
    conv_out_t* out;
    uint16_t out_count;

    uint32_t write_pos; // the next lump's place in the output
    uint8_t* dir; // CONV_DIR_BUF: the directory's last entries, to the scratch file
    uint16_t dir_count; // entries so far
    uint32_t lump_start; // of the lump being written

    struct conv_map* map; // conv_map.c: the map being converted

    // the reads through a few blocks of the IWAD, the least recently used
    // replaced; the writes gathered while they follow each other
    uint8_t* cache; // CONV_CACHE_BLOCKS x CONV_BLOCK
    uint32_t cache_block[CONV_CACHE_BLOCKS]; // which block each holds, +1 (0 none)
    uint32_t cache_used[CONV_CACHE_BLOCKS], cache_clock;
    uint8_t* wbuf; // CONV_WBUF bytes
    uint32_t wbuf_pos, wbuf_len; // where in the output, how many
} conv_t;

// all return false on an error, which conv_fail has written
bool conv_fail(conv_t* c, const char* what, const char* name);
void conv_progress(conv_t* c, uint8_t percent); // to the app, if it asked
bool conv_read(conv_t* c, uint32_t pos, void* buf, uint32_t len);
uint8_t* conv_load(conv_t* c, uint16_t lump); // malloc'ed, NULL on an error
int16_t conv_find(const conv_t* c, const char* name); // first lump with it, -1
uint32_t conv_read_column(
    conv_t* c,
    uint32_t pos,
    uint32_t size,
    uint32_t ofs,
    uint8_t* buf,
    uint32_t cap);
#define CONV_COLUMN_MAX 1024 // the longest picture column the converter takes
bool conv_emit(conv_t* c, uint16_t name_src, const void* data, uint32_t size);

// conv_gfx.c
bool conv_gfx_lump(conv_t* c, const conv_out_t* o);

// conv_map.c
bool conv_map_lump(conv_t* c, const conv_out_t* o);
void conv_map_free(conv_t* c);
bool conv_map_extra(conv_t* c, uint16_t marker); // E1MxSEC, SGT and NOD of a map

// conv_fz.c: the Flipper's lumps after jWadUtil's (fztex.py)
bool conv_fz_fullscreen(conv_t* c, const conv_out_t* o);
bool conv_fz_lumps(conv_t* c);

// conv_ui.c: FZLUM and FZUI, what the app used to hold of id's data
bool conv_ui_lumps(conv_t* c);

// conv_core.c, for the lumps the IWAD has no name for
int16_t conv_out_find(const conv_t* c, const char* name); // in the output list
bool conv_emit_named(conv_t* c, const char* name, const void* data, uint32_t size, bool size_zero);
// a lump written in pieces: begin, append..., end
bool conv_begin(conv_t* c);
bool conv_append(conv_t* c, const void* data, uint32_t len);
bool conv_end(conv_t* c, uint16_t name_src);
bool conv_end_named(conv_t* c, const char* name, bool size_zero);
bool conv_write_at(conv_t* c, uint32_t pos, const void* data, uint32_t len);

// conv_math.c
double conv_log(double x);
double conv_exp(double x);
double conv_pow(double x, double y);
double conv_sqrt(double x);
double conv_sin(double x);
double conv_cos(double x);
double conv_tan(double x);
double conv_tanh(double x);
int32_t conv_round_even(double v);

static inline size_t name_len(const char* name) {
    size_t n = 0;
    while(n < 8 && name[n])
        n++;
    return n;
}

static inline uint16_t rd16(const uint8_t* p) {
    return p[0] | p[1] << 8;
}
static inline uint32_t rd32(const uint8_t* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline void wr16(uint8_t* p, uint16_t v) {
    p[0] = v;
    p[1] = v >> 8;
}
static inline void wr32(uint8_t* p, uint32_t v) {
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static inline bool name_is(const char* name, const char* s) {
    return strncmp(name, s, 8) == 0 && (strlen(s) >= 8 || name[strlen(s)] == 0);
}

static inline bool name_starts(const char* name, const char* prefix) {
    return strncmp(name, prefix, strlen(prefix)) == 0;
}

#endif
