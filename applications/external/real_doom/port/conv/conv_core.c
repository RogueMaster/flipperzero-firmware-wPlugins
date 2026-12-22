// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the converter's frame (fzconv.h). The output's lumps are the
 * IWAD's, in its order, less what jWadUtil removes and with its changes made
 * lump by lump (conv_out_t.kind); each is made, written and freed before the
 * next, and the directory goes at the end.
 */

#include <stdlib.h>

#include "conv.h"

bool conv_fail(conv_t* c, const char* what, const char* name) {
    size_t n = 0;
    for(const char* s = what; *s && n + 1 < c->error_size; s++)
        c->error[n++] = *s;
    if(name)
        for(const char* s = " "; *s && n + 1 < c->error_size; s++)
            c->error[n++] = *s;
    for(uint8_t i = 0; name && i < 8 && name[i] && n + 1 < c->error_size; i++)
        c->error[n++] = name[i];
    c->error[n] = 0;
    return false;
}

void conv_progress(conv_t* c, uint8_t percent) {
    if(c->io->progress) c->io->progress(c->io->ctx, percent);
}

bool conv_read(conv_t* c, uint32_t pos, void* buf, uint32_t len) {
    if(pos + len > c->io->in_size) return conv_fail(c, "the WAD cannot be read", NULL);
    uint8_t* out = buf;
    while(len) {
        const uint32_t block = pos / CONV_BLOCK, at = pos % CONV_BLOCK;
        const uint32_t n = CONV_BLOCK - at < len ? CONV_BLOCK - at : len;
        uint8_t slot = 0;
        for(uint8_t i = 0; i < CONV_CACHE_BLOCKS; i++) {
            if(c->cache_block[i] == block + 1) {
                slot = i;
                goto hit;
            }
            if(c->cache_used[i] < c->cache_used[slot]) slot = i;
        }
        {
            const uint32_t start = block * CONV_BLOCK;
            const uint32_t size = c->io->in_size - start < CONV_BLOCK ? c->io->in_size - start :
                                                                        CONV_BLOCK;
            if(!c->io->read(c->io->ctx, start, c->cache + slot * CONV_BLOCK, size))
                return conv_fail(c, "the WAD cannot be read", NULL);
            c->cache_block[slot] = block + 1;
        }
    hit:
        c->cache_used[slot] = ++c->cache_clock;
        memcpy(out, c->cache + slot * CONV_BLOCK + at, n);
        out += n, pos += n, len -= n;
    }
    return true;
}

static bool flush(conv_t* c) {
    if(c->wbuf_len && !c->io->write(c->io->ctx, c->wbuf_pos, c->wbuf, c->wbuf_len))
        return conv_fail(c, "FZDOOM.WAD cannot be written", NULL);
    c->wbuf_len = 0;
    return true;
}

uint8_t* conv_load(conv_t* c, uint16_t lump) {
    const conv_in_t* l = &c->in[lump];
    uint8_t* p = malloc(l->size ? l->size : 1);
    if(!p) {
        conv_fail(c, "no memory for", l->name);
        return NULL;
    }
    if(!conv_read(c, l->pos, p, l->size)) {
        free(p);
        return NULL;
    }
    return p;
}

// a column of a picture lump (at pos, size bytes): its posts and the 0xff
// after them, read from the column's offset ofs; its length, 0 if damaged
uint32_t conv_read_column(
    conv_t* c,
    uint32_t pos,
    uint32_t size,
    uint32_t ofs,
    uint8_t* buf,
    uint32_t cap) {
    uint32_t have = 0, at = 0;
    for(;;) {
        // the post header (2 bytes) or the 0xff must be in the buffer
        while(have < at + 2 && ofs + have < size && have < cap) {
            const uint32_t n = size - (ofs + have) < 256 ? size - (ofs + have) : 256;
            const uint32_t m = cap - have < n ? cap - have : n;
            if(!conv_read(c, pos + ofs + have, buf + have, m)) return 0;
            have += m;
        }
        if(at >= have) return 0;
        if(buf[at] == 0xff) return at + 1;
        if(at + 1 >= have) return 0;
        at += buf[at + 1] + 4;
        if(at > cap) return 0;
    }
}

int16_t conv_find(const conv_t* c, const char* name) {
    for(uint16_t i = 0; i < c->in_count; i++)
        if(name_is(c->in[i].name, name)) return i;
    return -1;
}

// gathered while each write follows the last one
bool conv_write_at(conv_t* c, uint32_t pos, const void* data, uint32_t len) {
    if(!len) return true;
    if(pos != c->wbuf_pos + c->wbuf_len || c->wbuf_len + len > CONV_WBUF) {
        if(!flush(c)) return false;
        c->wbuf_pos = pos;
        if(len > CONV_WBUF)
            return c->io->write(c->io->ctx, pos, data, len) ?
                       true :
                       conv_fail(c, "FZDOOM.WAD cannot be written", NULL);
    }
    memcpy(c->wbuf + c->wbuf_len, data, len);
    c->wbuf_len += len;
    return true;
}

// --- the output: lumps one after another at 4-byte boundaries; their
// directory entries (16 bytes, the engine's format) go to a scratch file as
// the lumps end, and after the lumps at the end

// a lump starts: at the next 4-byte boundary
bool conv_begin(conv_t* c) {
    static const uint8_t zero[3];
    if(c->write_pos & 3) {
        const uint32_t pad = 4 - (c->write_pos & 3);
        if(!conv_write_at(c, c->write_pos, zero, pad)) return false;
        c->write_pos += pad;
    }
    c->lump_start = c->write_pos;
    return true;
}

bool conv_append(conv_t* c, const void* data, uint32_t len) {
    if(!conv_write_at(c, c->write_pos, data, len)) return false;
    c->write_pos += len;
    return true;
}

static bool dir_flush(conv_t* c) {
    const uint16_t n = c->dir_count % (CONV_DIR_BUF / 16);
    if(n && !c->io->dir_write(c->io->ctx, 16 * (c->dir_count - n), c->dir, 16 * n))
        return conv_fail(c, "the scratch file cannot be written", NULL);
    return true;
}

// the lump begun last ends here; size_zero: listed with size 0, as FZTX and
// FZSP are (the engine reads their size in them)
bool conv_end_named(conv_t* c, const char* name, bool size_zero) {
    const uint32_t size = c->write_pos - c->lump_start;
    if(c->dir_count == 0xffff) return conv_fail(c, "too many lumps", NULL);
    uint8_t* e = c->dir + 16 * (c->dir_count % (CONV_DIR_BUF / 16));
    wr32(e, c->lump_start);
    wr16(e + 4, size_zero || size >= 65536 ? 0 : size);
    wr16(e + 6, 0);
    memcpy(e + 8, name, 8);
    c->dir_count++;
    if(c->dir_count % (CONV_DIR_BUF / 16) == 0 &&
       !c->io->dir_write(c->io->ctx, 16 * (c->dir_count - CONV_DIR_BUF / 16), c->dir, CONV_DIR_BUF))
        return conv_fail(c, "the scratch file cannot be written", NULL);
    return true;
}

bool conv_end(conv_t* c, uint16_t name_src) {
    return conv_end_named(c, c->in[name_src].name, false);
}

// a whole lump at once; with data NULL, size bytes are left for it
bool conv_emit_named(conv_t* c, const char* name, const void* data, uint32_t size, bool size_zero) {
    if(!conv_begin(c) || (data && !conv_write_at(c, c->write_pos, data, size))) return false;
    c->write_pos += size;
    return conv_end_named(c, name, size_zero);
}

int16_t conv_out_find(const conv_t* c, const char* name) {
    for(uint16_t i = 0; i < c->out_count; i++)
        if(name_is(c->in[c->out[i].name_src].name, name)) return i;
    return -1;
}

// a lump of the output, at the next 4-byte boundary
bool conv_emit(conv_t* c, uint16_t name_src, const void* data, uint32_t size) {
    if(!conv_begin(c) || !conv_append(c, data, size)) return false;
    return conv_end(c, name_src);
}

// an input lump as it is, a piece at a time
static bool copy_lump(conv_t* c, uint16_t name_src, uint16_t data_src) {
    uint8_t buf[512];
    const conv_in_t* l = &c->in[data_src];
    if(!conv_begin(c)) return false;
    for(uint32_t at = 0; at < l->size; at += sizeof(buf)) {
        const uint32_t n = l->size - at < sizeof(buf) ? l->size - at : sizeof(buf);
        if(!conv_read(c, l->pos + at, buf, n) || !conv_append(c, buf, n)) return false;
    }
    return conv_end(c, name_src);
}

static bool read_directory(conv_t* c) {
    uint8_t h[12];
    if(!conv_read(c, 0, h, 12)) return false;
    if(memcmp(h, "IWAD", 4)) return conv_fail(c, "not an IWAD", NULL);
    const uint32_t n = rd32(h + 4), ofs = rd32(h + 8);
    if(n == 0 || n > 4096 || ofs + 16 * n > c->io->in_size)
        return conv_fail(c, "a damaged WAD directory", NULL);
    c->in = malloc(n * sizeof(conv_in_t));
    if(!c->in) return conv_fail(c, "no memory for the WAD directory", NULL);
    c->in_count = n;
    uint8_t e[16];
    for(uint32_t i = 0; i < n; i++) {
        if(!conv_read(c, ofs + 16 * i, e, 16)) return false;
        conv_in_t* l = &c->in[i];
        l->pos = rd32(e);
        l->size = rd32(e + 4);
        if(l->pos + l->size > c->io->in_size)
            return conv_fail(c, "a lump past the end of the WAD", NULL);
        // jWadUtil's names: trimmed and upper case
        for(uint8_t k = 0; k < 8; k++) {
            char ch = e[8 + k];
            if(ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
            l->name[k] = ch;
        }
        for(uint8_t k = 0; k < 8; k++) // a zero ends the name
            if(!l->name[k]) memset(l->name + k, 0, 8 - k);
    }
    return true;
}

// --- the output list (jWadUtil's WadFile operations on it) ---

static int16_t out_find(const conv_t* c, const char* name) {
    for(uint16_t i = 0; i < c->out_count; i++)
        if(name_is(c->in[c->out[i].name_src].name, name)) return i;
    return -1;
}

static void out_remove(conv_t* c, uint16_t i) {
    memmove(c->out + i, c->out + i + 1, (c->out_count - i - 1) * sizeof(conv_out_t));
    c->out_count--;
}

static void out_remove_prefix(conv_t* c, const char* prefix) {
    for(uint16_t i = 0; i < c->out_count;)
        if(name_starts(c->in[c->out[i].name_src].name, prefix))
            out_remove(c, i);
        else
            i++;
}

// the lumps between two markers get a kind
static bool out_mark_between(conv_t* c, const char* start, const char* end, uint8_t kind) {
    const int16_t a = out_find(c, start), b = out_find(c, end);
    if(a < 0 || b < a) return conv_fail(c, "a marker is missing:", a < 0 ? start : end);
    for(int16_t i = a + 1; i < b; i++)
        c->out[i].kind = kind;
    return true;
}

// WadProcessor.removeUnusedLumps: the prefixes it drops
static const char* const unused[] = {
    "AMMNUM",  "APBX",     "APLS",     "BAL2",    "BOSF",    "BRDR",    "D_",       "DEMO1",
    "DEMO2",   "DPBD",     "DPITMBK",  "DSBD",    "DSITMBK", "DMXGUS",  "GENMIDI",  "HELP1",
    "IFOG",    "MANF",     "M_DETAIL", "M_DIS",   "M_EPI",   "M_GD",    "M_LGTTL",  "M_MSENS",
    "M_PAUSE", "M_RDTHIS", "M_SCRNSZ", "M_SGTTL", "STARMS",  "STCDROM", "STCFN121", "STDISK",
    "STFB",    "STKEYS3",  "STKEYS4",  "STKEYS5", "STPB",    "STT",     "VERTEXES", "WIA",
    "WIBP",    "WIFRGS",   "WIKILRS",  "WILV1",   "WILV2",   "WIMINUS", "WIMSTAR",  "WIOSTF",
    "WIOSTS",  "WIP1",     "WIP2",     "WIP3",    "WIP4",    "WIURH1",  "WIVCTMS",
};

// WadProcessor.compressPictures: the pictures besides sprites and walls
static const char* const pictures[] = {"STC", "STF", "STG", "STK", "STY", "M_", "WI"};

static bool build_list(conv_t* c) {
    c->out = malloc(c->in_count * sizeof(conv_out_t));
    if(!c->out) return conv_fail(c, "no memory for the lump list", NULL);
    c->out_count = c->in_count;
    for(uint16_t i = 0; i < c->in_count; i++)
        c->out[i] = (conv_out_t){i, i, K_COPY};

    // the maps' lumps (THINGS .. BLOCKMAP after each E1Mn)
    for(uint8_t m = 1; m <= 9; m++) {
        const char name[8] = {'E', '1', 'M', '0' + m};
        const int16_t i = out_find(c, name);
        if(i < 0) return conv_fail(c, "a map is missing:", name);
        for(uint8_t k = 1; k <= 10; k++)
            c->out[i + k].kind = K_MAP;
    }

    int16_t i;
    if((i = out_find(c, "TEXTURE1")) < 0 ||
       (c->out[i].kind = K_TEXTURE1, (i = out_find(c, "PNAMES")) < 0))
        return conv_fail(c, "TEXTURE1 or PNAMES is missing", NULL);
    c->out[i].kind = K_PNAMES;

    // WadProcessor.processPlayerSprites: the player's frames are the
    // zombieman's (the same suffix), PLAYV0 POSSU0; not PLAYN0, PLAYW0
    for(uint16_t k = 0; k < c->out_count; k++) {
        const char* n = c->in[c->out[k].name_src].name;
        if(!name_starts(n, "PLAY") || name_starts(n, "PLAYPAL") || name_is(n, "PLAYN0") ||
           name_is(n, "PLAYW0"))
            continue;
        const char* suffix = name_is(n, "PLAYV0") ? "U0" : n + 4;
        const size_t sl = name_is(n, "PLAYV0") ? 2 : name_len(n) - 4;
        int16_t found = -1;
        for(uint16_t j = 0; j < c->out_count && found < 0; j++) {
            const char* p = c->in[c->out[j].name_src].name;
            const size_t pl = name_len(p);
            if(name_starts(p, "POSS") && pl >= sl && memcmp(p + pl - sl, suffix, sl) == 0)
                found = j;
        }
        if(found < 0) return conv_fail(c, "no zombieman frame for", n);
        c->out[k].data_src = c->out[found].data_src;
    }

    // removeUnusedLumps
    if((i = out_find(c, "CREDIT")) >= 0) out_remove(c, i);
    if((i = out_find(c, "SW18_7")) >= 0) // the first: a duplicate wall
        out_remove(c, i);
    for(uint8_t k = 0; k < sizeof(unused) / sizeof(unused[0]); k++)
        out_remove_prefix(c, unused[k]);
    // the flats but FLOOR4_8 (Doom8088 draws floors in a colour)
    const int16_t fs = out_find(c, "F_START"), fe = out_find(c, "F_END");
    if(fs < 0 || fe < fs) return conv_fail(c, "F_START or F_END is missing", NULL);
    for(int16_t k = fe; k >= fs; k--)
        if(!name_is(c->in[c->out[k].name_src].name, "FLOOR4_8")) out_remove(c, k);

    // processSoundEffects
    out_remove_prefix(c, "DS");
    for(uint16_t k = 0; k < c->out_count; k++)
        if(name_starts(c->in[c->out[k].name_src].name, "DP")) c->out[k].kind = K_DPSOUND;

    // jWadUtil's own pictures: STBAR stays the IWAD's (the Flipper does not
    // draw it; kept, the sprites keep jWadUtil's lump numbers); the
    // full-screen ones come from the IWAD's at the view's size
    static const char* const full[] = {"TITLEPIC", "HELP2", "WIMAP0"};
    for(uint8_t k = 0; k < 3; k++) {
        if((i = out_find(c, full[k])) < 0) return conv_fail(c, "a picture is missing:", full[k]);
        c->out[i].kind = K_FULLSCREEN;
    }

    // processSprites, processWalls, compressPictures
    if(!out_mark_between(c, "S_START", "S_END", K_SPRITE) ||
       !out_mark_between(c, "P1_START", "P1_END", K_WALL))
        return false;
    for(uint16_t k = 0; k < c->out_count; k++)
        for(uint8_t p = 0; p < sizeof(pictures) / sizeof(pictures[0]); p++)
            if(c->out[k].kind == K_COPY &&
               name_starts(c->in[c->out[k].name_src].name, pictures[p]))
                c->out[k].kind = K_PICTURE;
    return true;
}

bool fzconv_run(const fzconv_io_t* io, uint8_t stages, char* error, uint16_t error_size) {
    conv_t c = {.io = io, .error = error, .error_size = error_size};
    bool ok = (c.cache = malloc(CONV_CACHE_BLOCKS * CONV_BLOCK)) && (c.wbuf = malloc(CONV_WBUF)) &&
              (c.dir = malloc(CONV_DIR_BUF));
    if(!ok) conv_fail(&c, "no memory for the buffers", NULL);
    ok = ok && read_directory(&c) && build_list(&c);
    c.write_pos = 12;

    for(uint16_t k = 0; ok && k < c.out_count; k++) {
        const conv_out_t* o = &c.out[k];
        CONV_TRACK(c.in[o->name_src].name);
        if(o->kind == K_MAP)
            ok = conv_map_lump(&c, o);
        else if(o->kind == K_FULLSCREEN)
            ok = conv_fz_fullscreen(&c, o);
        else if(o->kind == K_COPY)
            ok = copy_lump(&c, o->name_src, o->data_src);
        else
            ok = conv_gfx_lump(&c, o);
        conv_progress(&c, (uint32_t)k * 50 / c.out_count); // the lumps: half the work
    }
    if(ok && (stages & FZCONV_FZ)) ok = conv_fz_lumps(&c);

    if(ok) {
        // the directory, then the header pointing at it
        uint8_t h[12];
        memcpy(h, "IWAD", 4);
        wr16(h + 4, c.dir_count);
        wr16(h + 6, 0);
        wr32(h + 8, c.write_pos);
        // the directory from the scratch file, after the lumps
        ok = dir_flush(&c);
        uint8_t buf[256];
        for(uint32_t at = 0; ok && at < 16u * c.dir_count; at += sizeof(buf)) {
            const uint32_t n = 16u * c.dir_count - at < sizeof(buf) ? 16u * c.dir_count - at :
                                                                      sizeof(buf);
            ok = io->dir_read(io->ctx, at, buf, n) ?
                     conv_write_at(&c, c.write_pos + at, buf, n) :
                     conv_fail(&c, "the scratch file cannot be read", NULL);
        }
        ok = ok && flush(&c) && io->write(io->ctx, 0, h, 12);
        if(!ok) conv_fail(&c, "FZDOOM.WAD cannot be written", NULL);
    }
    conv_map_free(&c);
    free(c.cache);
    free(c.wbuf);
    free(c.dir);
    free(c.in);
    free(c.out);
    return ok;
}
