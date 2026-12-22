// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the converter's Flipper lumps, as tools/fztex.py, fzspr.py,
 * fzsec.py and loudness.py make them from jWadUtil's WAD (see there for the
 * formats): FZTX (the walls composed, 4 bits a texel), FZSPR (the sprite
 * frame table), FZSP (the sprites at half size), E1MxSEC/SGT/NOD (conv_map.c),
 * the digitized sounds made loud for the piezo, and the full-screen pictures
 * at the view's size. jWadUtil's patches are not made again: a wall's column
 * x is the IWAD's column x - x % 4, a sprite's x - x % 2.
 */

#include <stdlib.h>

#include "conv.h"

#define FZTX_STEP  4
#define GRAY_FIRST 80 // the palette's gray ramp, 80..111
#define GRAY_LAST  111
#define FZ_W       120
#define FZ_H       64

// --- the 16 grays (fztex.py gray_codes)

typedef struct {
    uint8_t grays[16]; // palette index of each code, light to dark
    uint8_t nearest[256]; // each palette index's code
} gray_codes_t;

static double tone(double l) {
    l = (l - DC(0.02)) / (DC(0.75) - DC(0.02));
    l = l < DC(0.0) ? DC(0.0) : l > DC(1.0) ? DC(1.0) : l;
    return conv_pow(l, DC(0.55));
}

static double fabs_(double x) {
    return x < 0 ? -x : x;
}

static bool gray_codes(conv_t* c, gray_codes_t* g) {
    const int16_t pal = conv_find(c, "PLAYPAL");
    // on the heap: the app's thread has a 5 KB stack
    struct {
        uint8_t p[768];
        double lum[256];
        bool taken[256];
    }* t = malloc(sizeof(*t));
    if(pal < 0 || !t)
        return free(t),
               conv_fail(c, pal < 0 ? "PLAYPAL is missing" : "no memory for the grays", NULL);
    if(!conv_read(c, c->in[pal].pos, t->p, 768)) return free(t), false;
    const uint8_t* p = t->p;
    double* lum = t->lum;
    for(uint16_t i = 0; i < 256; i++)
        lum[i] = tone(
            (DC(0.299) * p[3 * i] + DC(0.587) * p[3 * i + 1] + DC(0.114) * p[3 * i + 2]) / 255);
    // the candidates, black and the ramp, light first (a stable sort)
    uint8_t cand[1 + GRAY_LAST - GRAY_FIRST + 1];
    uint8_t n = 0;
    cand[n++] = 0;
    for(uint16_t i = GRAY_FIRST; i <= GRAY_LAST; i++)
        cand[n++] = i;
    for(uint8_t i = 1; i < n; i++)
        for(uint8_t j = i; j > 0 && lum[cand[j - 1]] < lum[cand[j]]; j--) {
            const uint8_t t = cand[j];
            cand[j] = cand[j - 1], cand[j - 1] = t;
        }
    bool* taken = t->taken;
    memset(taken, 0, 256);
    for(uint8_t k = 0; k < 16; k++) {
        const double want = 1 - k / DC(15.0);
        int16_t best = -1;
        for(uint8_t i = 0; i < n; i++)
            if(!taken[cand[i]] &&
               (best < 0 || fabs_(lum[cand[i]] - want) < fabs_(lum[best] - want)))
                best = cand[i];
        g->grays[k] = best;
        taken[best] = true;
    }
    for(uint8_t i = 1; i < 16; i++) // light first, stable
        for(uint8_t j = i; j > 0 && lum[g->grays[j - 1]] < lum[g->grays[j]]; j--) {
            const uint8_t t = g->grays[j];
            g->grays[j] = g->grays[j - 1], g->grays[j - 1] = t;
        }
    for(uint16_t i = 0; i < 256; i++) {
        uint8_t best = 0;
        for(uint8_t k = 1; k < 16; k++)
            if(fabs_(lum[g->grays[k]] - lum[i]) < fabs_(lum[g->grays[best]] - lum[i])) best = k;
        g->nearest[i] = best;
    }
    free(t);
    return true;
}

// the column of a patch's data that jWadUtil's column x shows
static uint32_t patch_column(const uint8_t* patch, uint16_t x, uint8_t step) {
    return rd32(patch + 8 + 4 * (x - x % step));
}

// --- FZTX

static bool fztx(conv_t* c, const gray_codes_t* g) {
    const int16_t t = conv_find(c, "TEXTURE1"), pn = conv_find(c, "PNAMES");
    uint8_t* tex = t < 0 ? NULL : conv_load(c, t);
    uint8_t* names = tex && pn >= 0 ? conv_load(c, pn) : NULL;
    if(!names)
        return free(tex),
               (t < 0 || pn < 0) ? conv_fail(c, "TEXTURE1 or PNAMES is missing", NULL) : false;
    const uint32_t numtex = rd32(tex), npatches = rd32(names);
    // the columns each texture has: its width rounded down to a power of 2, every 4th
    uint32_t total = 28 + 4 * numtex;
    for(uint32_t i = 0; i < numtex; i++) {
        const uint16_t width = rd16(tex + rd32(tex + 4 + 4 * i) + 12);
        uint16_t w = 1;
        while(w * 2 <= width)
            w *= 2;
        total += 16 * ((w + FZTX_STEP - 1) / FZTX_STEP);
    }
    const uint32_t start = (c->write_pos + 3) & ~3u;
    bool ok = conv_emit_named(c, "FZTX\0\0\0\0", NULL, total, true);
    uint8_t head[28];
    memcpy(head, "FZTX", 4);
    wr16(head + 4, numtex);
    wr16(head + 6, FZTX_STEP);
    wr32(head + 8, total);
    memcpy(head + 12, g->grays, 16);
    ok = ok && conv_write_at(c, start, head, 28);

    uint32_t at = 28 + 4 * numtex;
    for(uint32_t i = 0; ok && i < numtex; i++) {
        uint8_t o4[4];
        wr32(o4, at);
        if(!(ok = conv_write_at(c, start + 12 + 16 + 4 * i, o4, 4))) break;
        const uint8_t* m = tex + rd32(tex + 4 + 4 * i);
        const uint16_t width = rd16(m + 12), height = rd16(m + 14), patches = rd16(m + 20);
        uint16_t w = 1;
        while(w * 2 <= width)
            w *= 2;
        uint8_t* colbuf = malloc(height + 1);
        uint8_t out[16];
        if(!colbuf) {
            ok = conv_fail(c, "no memory for a texture", NULL);
            break;
        }
        // each patch's place, size and width; its columns are read as needed
        uint32_t* ppos = calloc(patches, sizeof(uint32_t));
        uint32_t* psize = calloc(patches, sizeof(uint32_t));
        int16_t* pwidth = calloc(patches, sizeof(int16_t));
        uint8_t* post = malloc(CONV_COLUMN_MAX);
        if(!ppos || !psize || !pwidth || !post) ok = conv_fail(c, "no memory for a texture", NULL);
        for(uint16_t k = 0; ok && k < patches; k++) {
            const uint16_t pi = rd16(m + 22 + 10 * k + 4);
            if(pi >= npatches) {
                ok = conv_fail(c, "a texture with a missing patch", NULL);
                break;
            }
            char pname[8];
            for(uint8_t q = 0; q < 8; q++) {
                char ch = names[4 + 8 * pi + q];
                pname[q] = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
            }
            for(uint8_t q = 0; q < 8; q++) // a zero ends the name
                if(!pname[q]) memset(pname + q, 0, 8 - q);
            const int16_t o = conv_out_find(c, pname);
            if(o < 0) {
                ok = conv_fail(c, "a patch is missing:", pname);
                break;
            }
            ppos[k] = c->in[c->out[o].data_src].pos;
            psize[k] = c->in[c->out[o].data_src].size;
            uint8_t h[2];
            ok = psize[k] >= 8 && conv_read(c, ppos[k], h, 2);
            pwidth[k] = rd16(h);
            if(psize[k] < 8) ok = conv_fail(c, "a damaged patch:", pname);
        }
        for(uint16_t x = 0; ok && x < w; x += FZTX_STEP) {
            memset(colbuf, 0, height);
            for(uint16_t k = 0; k < patches; k++) {
                const int16_t originx = rd16(m + 22 + 10 * k), originy = rd16(m + 22 + 10 * k + 2);
                const int16_t px = x - originx;
                if(px < 0 || px >= pwidth[k]) continue;
                // jWadUtil's column x is the patch's x - x % 4
                uint8_t o4[4];
                if(!(ok = conv_read(c, ppos[k] + 8 + 4 * (uint32_t)(px - px % 4), o4, 4))) break;
                const uint32_t n =
                    rd32(o4) < psize[k] ?
                        conv_read_column(c, ppos[k], psize[k], rd32(o4), post, CONV_COLUMN_MAX) :
                        0;
                if(!n) {
                    ok = conv_fail(c, "a damaged patch column", NULL);
                    break;
                }
                for(uint32_t q = 0; post[q] != 0xff; q += post[q + 1] + 4)
                    for(uint16_t r = 0; r < post[q + 1]; r++) {
                        const int32_t y = originy + post[q] + r;
                        if(y >= 0 && y < height) colbuf[y] = post[q + 3 + r];
                    }
            }
            // every 2nd row of 128 (the texture repeated), the mean of 2 of those
            uint8_t codes[64];
            for(uint8_t r = 0; r < 64; r++)
                codes[r] = g->nearest[colbuf[(2 * r) % height]];
            for(uint8_t r = 0; r < 32; r++) {
                const uint8_t a = (codes[2 * r] + codes[2 * r + 1] + 1) / 2;
                if(r & 1)
                    out[r / 2] |= a << 4;
                else
                    out[r / 2] = a;
            }
            ok = conv_write_at(c, start + at, out, 16);
            at += 16;
        }
        free(ppos), free(psize), free(pwidth), free(post), free(colbuf);
    }
    free(tex), free(names);
    return ok;
}

// --- FZSPR (fzspr.py: R_InitSprites' frame table)

// the engine's sprnames (engine/info.c), in its order
static const char sprnames[] =
    "TROOSHTGPUNGPISGPISFSHTFCHGGCHGFMISGMISFSAWGBLUDPUFFBAL1MISLTFOGPLAYPOSSSPOSSARGBAL7BOSSARM1"
    "ARM2BAR1BEXPBON1BON2BKEYRKEYYKEYSTIMMEDISOULPINSSUITPMAPPVISCLIPAMMOROCKBROKSHELSBOXBPAKMGUN"
    "CSAWLAUNSHOTCOLUPOL5CANDCBRAELECTRED";
#define NUMSPRNAMES ((sizeof(sprnames) - 1) / 4)

typedef struct {
    int16_t lump[8];
    uint8_t flip, rotate; // rotate: 0 none yet, 1 no, 2 yes
} frame_t;

static void install(frame_t* f, int16_t lump, uint8_t rotation, bool flipped) {
    if(rotation == 0) // the lump is used for all rotations
    {
        f->flip = 0;
        for(uint8_t r = 0; r < 8; r++)
            if(f->lump[r] == -1) {
                f->lump[r] = lump;
                if(flipped) f->flip |= 1 << r;
                f->rotate = 1;
            }
        return;
    }
    rotation--;
    if(f->lump[rotation] == -1) {
        f->lump[rotation] = lump;
        if(flipped)
            f->flip |= 1 << rotation;
        else
            f->flip &= ~(1 << rotation);
        f->rotate = 2;
    }
}

static bool fzspr(conv_t* c) {
    const int16_t first = conv_out_find(c, "S_START") + 1, last = conv_out_find(c, "S_END") - 1;
    if(first <= 0 || last < first) return conv_fail(c, "S_START or S_END is missing", NULL);
    frame_t* frames = malloc(29 * sizeof(frame_t) * NUMSPRNAMES);
    uint16_t* firsts = malloc(2 * (NUMSPRNAMES + 1));
    if(!frames || !firsts)
        return free(frames), free(firsts), conv_fail(c, "no memory for FZSPR", NULL);
    uint16_t total = 0;
    bool ok = true;
    for(uint16_t s = 0; ok && s < NUMSPRNAMES; s++) {
        frame_t* f = frames + total;
        for(uint8_t k = 0; k < 29; k++) {
            memset(f[k].lump, 0xff, sizeof(f[k].lump));
            f[k].flip = f[k].rotate = 0;
        }
        int16_t maxframe = -1;
        // the engine walks a hash chain that has the later lumps first
        for(int16_t l = last; l >= first; l--) {
            const char* n = c->in[c->out[l].name_src].name;
            if(memcmp(n, sprnames + 4 * s, 4)) continue;
            const int16_t fr = n[4] - 'A';
            if(fr < 0 || fr >= 29) {
                ok = conv_fail(c, "a sprite frame out of range:", n);
                break;
            }
            install(&f[fr], l, n[5] - '0', false);
            maxframe = fr > maxframe ? fr : maxframe;
            if(n[6]) {
                const int16_t fr2 = n[6] - 'A';
                if(fr2 < 0 || fr2 >= 29) {
                    ok = conv_fail(c, "a sprite frame out of range:", n);
                    break;
                }
                install(&f[fr2], l, n[7] - '0', true);
                maxframe = fr2 > maxframe ? fr2 : maxframe;
            }
        }
        for(int16_t k = 0; ok && k <= maxframe; k++) {
            bool missing = false;
            for(uint8_t r = 0; r < 8; r++)
                missing |= f[k].lump[r] == -1;
            if(!f[k].rotate || (f[k].rotate == 2 && missing))
                ok = conv_fail(c, "a sprite frame without patches:", sprnames + 4 * s);
        }
        firsts[s] = total;
        total += maxframe + 1;
    }
    firsts[NUMSPRNAMES] = total;
    const uint32_t size = 6 + 2 * (NUMSPRNAMES + 1) + 18 * total;
    uint8_t* out = ok ? malloc(size) : NULL;
    if(ok && !out) ok = conv_fail(c, "no memory for FZSPR", NULL);
    if(ok) {
        memcpy(out, "FZSP", 4);
        wr16(out + 4, NUMSPRNAMES);
        for(uint16_t s = 0; s <= NUMSPRNAMES; s++)
            wr16(out + 6 + 2 * s, firsts[s]);
        uint8_t* o = out + 6 + 2 * (NUMSPRNAMES + 1);
        for(uint16_t k = 0; k < total; k++, o += 18) {
            for(uint8_t r = 0; r < 8; r++)
                wr16(o + 2 * r, frames[k].lump[r]);
            o[16] = frames[k].flip;
            o[17] = frames[k].rotate == 2;
        }
        ok = conv_emit_named(c, "FZSPR\0\0\0", out, size, false);
    }
    free(out), free(frames), free(firsts);
    return ok;
}

// --- FZSP (fztex.py fzsp: the sprites at half the columns and rows)

// a record: header, column offsets, columns; NULL out only measures it
static uint32_t sprite_record(
    const uint8_t* p,
    uint32_t psize,
    const gray_codes_t* g,
    uint8_t* out,
    uint16_t* longest) {
    const int16_t width = rd16(p);
    const uint16_t half = (width + 1) / 2;
    uint32_t at = 8 + 2 * half;
    if(out) memcpy(out, p, 8);
    for(uint16_t col = 0; col < half; col++) {
        if(out) wr16(out + 8 + 2 * col, at);
        const uint32_t start = at;
        uint32_t q = patch_column(p, 2 * col, 2);
        while(q < psize && p[q] != 0xff) {
            const uint8_t top = p[q], length = p[q + 1];
            if(out) out[at] = top, out[at + 1] = length;
            at += 2;
            uint8_t pending = 0;
            uint16_t means = 0;
            for(uint16_t r = 0; r < length; r += 2) {
                const uint8_t a = g->nearest[p[q + 3 + r]];
                const uint8_t mean = r + 1 < length ? (a + g->nearest[p[q + 4 + r]] + 1) / 2 : a;
                if(means++ & 1) {
                    if(out) out[at] = pending | mean << 4;
                    at++;
                } else
                    pending = mean;
            }
            if(means & 1) // the odd one with a 0 after it
            {
                if(out) out[at] = pending;
                at++;
            }
            q += length + 4;
        }
        if(out) out[at] = 0xff;
        at++;
        if(at - start > *longest) *longest = at - start;
    }
    return at;
}

static bool fzsp(conv_t* c, const gray_codes_t* g) {
    const int16_t first = conv_out_find(c, "S_START") + 1, end = conv_out_find(c, "S_END");
    if(first <= 0 || end < first) return conv_fail(c, "S_START or S_END is missing", NULL);
    const uint16_t count = end - first;
    // the records' sizes first, for the table
    uint32_t total = 8 + 4 * count;
    uint16_t longest = 0;
    bool ok = true;
    for(uint16_t i = 0; ok && i < count; i++) {
        const conv_in_t* l = &c->in[c->out[first + i].data_src];
        uint8_t* p = conv_load(c, c->out[first + i].data_src);
        if(!(ok = p != NULL)) break;
        total += sprite_record(p, l->size, g, NULL, &longest);
        free(p);
    }
    const uint32_t start = (c->write_pos + 3) & ~3u;
    ok = ok && conv_emit_named(c, "FZSP\0\0\0\0", NULL, total, true);
    uint8_t head[8];
    memcpy(head, "FZSP", 4);
    wr16(head + 4, count);
    wr16(head + 6, longest);
    ok = ok && conv_write_at(c, start, head, 8);
    uint32_t at = 8 + 4 * count;
    for(uint16_t i = 0; ok && i < count; i++) {
        const conv_in_t* l = &c->in[c->out[first + i].data_src];
        uint8_t* p = conv_load(c, c->out[first + i].data_src);
        uint16_t dummy = 0;
        const uint32_t size = p ? sprite_record(p, l->size, g, NULL, &dummy) : 0;
        uint8_t* rec = p ? malloc(size) : NULL;
        if(p && !rec)
            ok = conv_fail(c, "no memory for a sprite", NULL);
        else if(!p)
            ok = false;
        if(ok) {
            sprite_record(p, l->size, g, rec, &dummy);
            uint8_t o4[4];
            wr32(o4, at);
            ok = conv_write_at(c, start + 8 + 4 * i, o4, 4) &&
                 conv_write_at(c, start + at, rec, size);
            at += size;
        }
        free(rec), free(p);
    }
    return ok;
}

// --- the full-screen pictures: the IWAD's 320x200 patch at 120x64, the
// nearest pixel

bool conv_fz_fullscreen(conv_t* c, const conv_out_t* o) {
    const conv_in_t* l = &c->in[o->data_src];
    uint8_t head[8];
    uint8_t* out = malloc(FZ_W * FZ_H);
    uint8_t* post = malloc(CONV_COLUMN_MAX);
    uint8_t col[256];
    bool ok = out && post && conv_read(c, l->pos, head, 8);
    const int16_t width = rd16(head), height = rd16(head + 2);
    if(ok && !(width > 0 && height > 0 && height <= 256 && 8u + 4u * width <= l->size))
        ok = conv_fail(c, "a damaged picture", c->in[o->name_src].name);
    else if(!out || !post)
        conv_fail(c, "no memory for a picture", NULL);
    for(uint16_t x = 0; ok && x < FZ_W; x++) {
        uint8_t o4[4];
        if(!(ok = conv_read(c, l->pos + 8 + 4 * (x * width / FZ_W), o4, 4))) break;
        const uint32_t n = conv_read_column(c, l->pos, l->size, rd32(o4), post, CONV_COLUMN_MAX);
        if(!n) {
            ok = conv_fail(c, "a damaged picture", c->in[o->name_src].name);
            break;
        }
        memset(col, 0, sizeof(col));
        for(uint32_t q = 0; post[q] != 0xff; q += post[q + 1] + 4)
            for(uint16_t r = 0; r < post[q + 1] && post[q] + r < 256; r++)
                col[post[q] + r] = post[q + 3 + r];
        for(uint16_t y = 0; y < FZ_H; y++)
            out[y * FZ_W + x] = col[y * height / FZ_H];
    }
    if(ok) ok = conv_emit(c, o->name_src, out, FZ_W * FZ_H);
    free(out), free(post);
    return ok;
}

// --- the digitized sounds (fztex.py digital_sounds, loudness.py)

#define RATE_HP     DC(280.0)
#define PRESENCE_HZ DC(1800.0)
#define PRESENCE_DB DC(5.0)
#define TARGET_RMS  DC(0.45)
#define MAX_GAIN_DB DC(14.0)
#define ATTACK_S    DC(0.005)
#define RELEASE_S   DC(0.12)
#define DRIVE       DC(1.6)
#define PI          DC(3.14159265358979323846)

// loud(): high-pass, presence shelf, compressor, soft limiter, in place on
// the 8-bit samples (their values as -1..1 divided by peak first). The
// coefficients are worked out in double, the samples in float: the Flipper's
// FPU does float only, and doubles in software took minutes for the sounds.
// The 8-bit result is loudness.py's or one off now and then.
// a biquad, direct form II transposed (scipy's lfilter and sosfilt)
typedef struct {
    float b0, b1, b2, a1, a2, z1, z2;
} biquadf_t;

static float biquadf(biquadf_t* f, float x) {
    const float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

// e^x for x >= 0 to about 1e-7: 2^(integer part) by the exponent bits, 2^(the
// rest) by a polynomial
static float fast_exp(float x) {
    float t = x * 1.4426950408889634f; // log2(e)
    if(t > 126.0f) t = 126.0f;
    const int32_t i = (int32_t)t;
    const float f = t - (float)i;
    const float p =
        1.0f + f * (0.6931472f +
                    f * (0.2402265f +
                         f * (0.0555041f + f * (0.0096181f + f * (0.0013333f + f * 0.0001540f)))));
    union {
        float v;
        int32_t b;
    } u = {p};
    u.b += i << 23;
    return u.v;
}

static float fast_tanh(float x) {
    const float a = x < 0 ? -x : x;
    const float t = 1.0f - 2.0f / (fast_exp(2.0f * a) + 1.0f);
    return x < 0 ? -t : t;
}

static void loud(uint8_t* s, uint32_t n, double rate, double peak) {
    if(!n) return;
    // signal.butter(2, 280, "highpass"): the bilinear transform, prewarped
    const double k = conv_tan(PI * RATE_HP / rate), r2 = conv_sqrt(DC(2.0));
    const double norm = 1 / (1 + r2 * k + k * k);
    biquadf_t hp = {
        (float)norm,
        (float)(-2 * norm),
        (float)norm,
        (float)(2 * (k * k - 1) * norm),
        (float)((1 - r2 * k + k * k) * norm),
        0,
        0};
    // _high_shelf: RBJ cookbook, S = 1
    const double a = conv_pow(10, PRESENCE_DB / 40), w0 = 2 * PI * PRESENCE_HZ / rate;
    const double cosw = conv_cos(w0), alpha = conv_sin(w0) / 2 * conv_sqrt(DC(2.0)),
                 sa = conv_sqrt(a);
    const double d0 = (a + 1) - (a - 1) * cosw + 2 * sa * alpha;
    biquadf_t shelf = {
        (float)(a * ((a + 1) + (a - 1) * cosw + 2 * sa * alpha) / d0),
        (float)(-2 * a * ((a - 1) + (a + 1) * cosw) / d0),
        (float)(a * ((a + 1) + (a - 1) * cosw - 2 * sa * alpha) / d0),
        (float)(2 * ((a - 1) - (a + 1) * cosw) / d0),
        (float)(((a + 1) - (a - 1) * cosw - 2 * sa * alpha) / d0),
        0,
        0};
    const float up = (float)conv_exp(-1 / (ATTACK_S * rate)),
                down = (float)conv_exp(-1 / (RELEASE_S * rate));
    const float peak_target = (float)(TARGET_RMS * DC(1.6)),
                max_gain = (float)conv_pow(10, MAX_GAIN_DB / 20);
    const float scale = (float)(127 / conv_tanh(DRIVE)), drive = (float)DRIVE,
                in = (float)(1 / (DC(128.0) * peak));
    float e = 0;
    for(uint32_t i = 0; i < n; i++) {
        const float v = biquadf(&shelf, biquadf(&hp, (float)((int32_t)s[i] - 128) * in));
        const float av = v < 0 ? -v : v;
        e = av > e ? up * e + (1 - up) * av : down * e + (1 - down) * av;
        float gain = peak_target / (e > 1e-4f ? e : 1e-4f);
        if(gain > max_gain) gain = max_gain;
        // numpy's round, half to even
        const float x = fast_tanh(v * gain * drive) * scale + 128.0f;
        int32_t out = (int32_t)x;
        const float d = x - (float)out;
        out += d > 0.5f || (d == 0.5f && (out & 1));
        s[i] = out < 0 ? 0 : out > 255 ? 255 : out;
    }
}

static bool digital_sound(conv_t* c, const char* dp) {
    char ds[8];
    memcpy(ds, dp, 8);
    ds[0] = 'D', ds[1] = 'S';
    const int16_t l = conv_find(c, ds);
    if(l < 0 || c->in[l].size < 8) return conv_emit_named(c, ds, NULL, 0, false);
    uint8_t* pcm = conv_load(c, l);
    if(!pcm) return false;
    uint32_t count = rd32(pcm + 4);
    uint16_t rate = rd16(pcm + 2);
    if(8 + count > c->in[l].size) count = c->in[l].size - 8;
    uint8_t* s = pcm + 8;
    if(rate == 22050) // every second sample, averaged with the next
    {
        uint32_t n = 0;
        for(uint32_t i = 0; i < count; i += 2)
            s[n++] = (s[i] + s[i + 1 < count ? i + 1 : count - 1]) / 2;
        count = n;
        rate = 11025;
        wr16(pcm + 2, rate);
        wr32(pcm + 4, count);
    }
    uint8_t peak = 0; // the largest |sample - 128|
    for(uint32_t i = 0; i < count; i++) {
        const uint8_t av = s[i] < 128 ? 128 - s[i] : s[i] - 128;
        peak = av > peak ? av : peak;
    }
    loud(s, count, rate, peak ? peak / DC(128.0) : DC(1.0));
    const bool ok = count + 8 < 65536 ? conv_emit_named(c, ds, pcm, 8 + count, false) :
                                        conv_fail(c, "a sound too long:", ds);
    free(pcm);
    return ok;
}

bool conv_fz_lumps(conv_t* c) {
    gray_codes_t* g = malloc(sizeof(gray_codes_t));
    if(!g) return conv_fail(c, "no memory for the grays", NULL);
    bool ok = gray_codes(c, g) && (CONV_TRACK("FZTX"), fztx(c, g)) &&
              (conv_progress(c, 65), CONV_TRACK("FZSPR"), fzspr(c)) &&
              (CONV_TRACK("FZSP"), fzsp(c, g)) && (conv_progress(c, 75), true);
    free(g);
    for(uint8_t m = 1; ok && m <= 9; m++) {
        const char name[8] = {'E', '1', 'M', '0' + m};
        CONV_TRACK(name);
        conv_progress(c, 75 + 2 * m);
        ok = conv_map_extra(c, conv_find(c, name));
    }
    for(uint16_t k = 0; ok && k < c->out_count; k++)
        if(c->out[k].kind == K_DPSOUND)
            CONV_TRACK("DS"), conv_progress(c, 93 + 6 * k / c->out_count),
                ok = digital_sound(c, c->in[c->out[k].name_src].name);
    return ok && conv_ui_lumps(c);
}
