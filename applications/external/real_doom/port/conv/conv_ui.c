// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the converter's lumps that used to be compiled into the app
 * from doom1.wad, so that the app holds none of id's data:
 *
 *   FZLUM  the light table (tools/mklum.py): uint8 base[256], a palette
 *          index's luminance (0..63) in full light; uint8 curve[34][64],
 *          per light level what each luminance becomes
 *   FZUI   the loader's graphics (tools/mkui.py): Doom's logo at 123x60 and
 *          60x29, 4 bits a pixel (0 transparent, 1..15 brightness, low nibble
 *          first, rows padded to whole bytes); the menu font, '!'..'_':
 *          uint8 width[63], then 7 rows a glyph, a byte a row (bit 0 left)
 */

#include <stdlib.h>

#include "conv.h"

#define LOGO_BIG_W   123
#define LOGO_BIG_H   60
#define LOGO_SMALL_W 60
#define LOGO_SMALL_H 29
#define FONT_FIRST   33
#define FONT_LAST    95
#define FONT_H       7

static bool load_palette(conv_t* c, uint8_t* pal) {
    const int16_t l = conv_find(c, "PLAYPAL");
    if(l < 0) return conv_fail(c, "PLAYPAL is missing", NULL);
    return conv_read(c, c->in[l].pos, pal, 768);
}

// --- FZLUM

static bool fzlum(conv_t* c) {
    const int16_t cm = conv_find(c, "COLORMAP");
    uint8_t* pal = malloc(768); // the app's thread has a 5 KB stack
    if(!pal || !load_palette(c, pal))
        return free(pal), pal ? false : conv_fail(c, "no memory for FZLUM", NULL);
    if(cm < 0 || c->in[cm].size < 34 * 256)
        return free(pal), conv_fail(c, "COLORMAP is missing", NULL);
    uint8_t* cmap = conv_load(c, cm);
    uint8_t* out = cmap ? malloc(256 + 34 * 64) : NULL;
    if(!out)
        return free(pal), free(cmap), cmap ? conv_fail(c, "no memory for FZLUM", NULL) : false;
    uint8_t lum[256];
    for(uint16_t i = 0; i < 256; i++) {
        double l =
            (DC(0.299) * pal[3 * i] + DC(0.587) * pal[3 * i + 1] + DC(0.114) * pal[3 * i + 2]) /
            255;
        l = (l - DC(0.02)) / (DC(0.75) - DC(0.02));
        l = l < DC(0.0) ? DC(0.0) : l > DC(1.0) ? DC(1.0) : l;
        lum[i] = conv_round_even(conv_pow(l, DC(0.55)) * 63);
    }
    uint8_t* base = out;
    for(uint16_t i = 0; i < 256; i++)
        base[i] = lum[cmap[i]];
    for(uint8_t m = 0; m < 34; m++) {
        uint32_t sum[64] = {0}, count[64] = {0};
        for(uint16_t i = 0; i < 256; i++)
            sum[base[i]] += lum[cmap[256 * m + i]], count[base[i]]++;
        for(uint8_t b = 0; b < 64; b++) {
            uint8_t src = b; // no palette index has it: the nearest that does
            if(!count[b])
                for(uint8_t d = 1; d < 64; d++)
                    if((b >= d && count[b - d]) || (b + d < 64 && count[b + d])) {
                        src = b >= d && count[b - d] ? b - d : b + d;
                        break;
                    }
            // round(sum / count), half to even, in integers
            const uint32_t q = sum[src] / count[src], r = sum[src] % count[src];
            out[256 + 64 * m + b] =
                2 * r > count[src] || (2 * r == count[src] && (q & 1)) ? q + 1 : q;
        }
    }
    const bool ok = conv_emit_named(c, "FZLUM\0\0\0", out, 256 + 34 * 64, false);
    free(pal), free(cmap), free(out);
    return ok;
}

// --- FZUI

// a patch's pixels as palette indices, -1 where transparent
static int16_t* patch_pixels(conv_t* c, const char* name, int16_t* w, int16_t* h, int16_t* top) {
    const int16_t l = conv_find(c, name);
    uint8_t* p = l < 0 ? NULL : conv_load(c, l);
    if(!p) return l < 0 ? (conv_fail(c, "a picture is missing:", name), NULL) : NULL;
    const uint32_t size = c->in[l].size;
    *w = rd16(p), *h = rd16(p + 2), *top = -(int16_t)rd16(p + 6);
    int16_t* px = *w > 0 && *h > 0 && 8u + 4u * *w <= size ? malloc(sizeof(int16_t) * *w * *h) :
                                                             NULL;
    if(!px) {
        free(p);
        conv_fail(c, "a damaged picture:", name);
        return NULL;
    }
    for(int32_t i = 0; i < *w * *h; i++)
        px[i] = -1;
    for(int16_t x = 0; x < *w; x++) {
        uint32_t q = rd32(p + 8 + 4 * x);
        while(q + 1 < size && p[q] != 0xff) {
            const uint8_t y0 = p[q], length = p[q + 1];
            for(uint16_t j = 0; j < length && y0 + j < *h && q + 3 + j < size; j++)
                px[(y0 + j) * *w + x] = p[q + 3 + j];
            q += length + 4;
        }
    }
    free(p);
    return px;
}

// mkui.py brightness(): red counts more, as in the logo
static double bright(const uint8_t* pal, uint8_t i) {
    return (DC(0.6) * pal[3 * i] + DC(0.3) * pal[3 * i + 1] + DC(0.1) * pal[3 * i + 2]) / 255;
}

// a pixel of a logo at w x h: the mean brightness of what it covers, scaled
// by area; -1 transparent (less than half of what it covers is opaque)
static double logo_pixel(
    const int16_t* px,
    int16_t sw,
    int16_t sh,
    const uint8_t* pal,
    uint16_t w,
    uint16_t h,
    uint16_t x,
    uint16_t y) {
    double sum = 0, cover = 0, opaque = 0;
    const double x0 = (double)x * sw / w, x1 = (double)(x + 1) * sw / w;
    const double y0 = (double)y * sh / h, y1 = (double)(y + 1) * sh / h;
    for(int16_t sy = (int16_t)y0; sy < sh && sy < y1; sy++)
        for(int16_t sx = (int16_t)x0; sx < sw && sx < x1; sx++) {
            const double a = ((sx + 1 < x1 ? sx + 1 : x1) - (sx > x0 ? sx : x0)) *
                             ((sy + 1 < y1 ? sy + 1 : y1) - (sy > y0 ? sy : y0));
            cover += a;
            if(px[sy * sw + sx] >= 0) opaque += a, sum += a * bright(pal, px[sy * sw + sx]);
        }
    return opaque * 2 >= cover ? sum / opaque : -1;
}

// a logo at w x h as nibbles: its brightness stretched to the brightest
// pixel (^0.55); two passes, the brightest first
static void logo(
    const int16_t* px,
    int16_t sw,
    int16_t sh,
    const uint8_t* pal,
    uint16_t w,
    uint16_t h,
    uint8_t* out) {
    double hi = 0;
    for(uint16_t y = 0; y < h; y++)
        for(uint16_t x = 0; x < w; x++) {
            const double v = logo_pixel(px, sw, sh, pal, w, h, x, y);
            hi = v > hi ? v : hi;
        }
    const uint16_t row = (w + 1) / 2;
    memset(out, 0, row * h);
    for(uint16_t y = 0; y < h; y++)
        for(uint16_t x = 0; x < w; x++) {
            const double v = logo_pixel(px, sw, sh, pal, w, h, x, y);
            if(v < 0) continue;
            double b = conv_pow(v / (hi ? hi : 1), DC(0.55));
            b = b > 1 ? 1 : b;
            const uint8_t n =
                1 + (uint8_t)(b * 14 + DC(0.5) < 14 ? (int32_t)(b * 14 + DC(0.5)) : 14);
            out[y * row + x / 2] |= n << (4 * (x & 1));
        }
}

static bool fzui(conv_t* c) {
    uint8_t* pal = malloc(768); // the app's thread has a 5 KB stack
    if(!pal || !load_palette(c, pal))
        return free(pal), pal ? false : conv_fail(c, "no memory for FZUI", NULL);
    const uint32_t big = (LOGO_BIG_W + 1) / 2 * LOGO_BIG_H,
                   small = (LOGO_SMALL_W + 1) / 2 * LOGO_SMALL_H;
    const uint16_t glyphs = FONT_LAST - FONT_FIRST + 1;
    const uint32_t size = big + small + glyphs + glyphs * FONT_H;
    uint8_t* out = calloc(1, size);
    if(!out) return free(pal), conv_fail(c, "no memory for FZUI", NULL);
    int16_t w, h, top;
    int16_t* px = patch_pixels(c, "M_DOOM", &w, &h, &top);
    bool ok = px != NULL;
    if(ok) {
        logo(px, w, h, pal, LOGO_BIG_W, LOGO_BIG_H, out);
        logo(px, w, h, pal, LOGO_SMALL_W, LOGO_SMALL_H, out + big);
    }
    free(px);
    uint8_t* width = out + big + small;
    uint8_t* font = width + glyphs;
    for(uint16_t g = 0; ok && g < glyphs; g++) {
        char name[9] = "STCFN000";
        name[5] = '0' + (FONT_FIRST + g) / 100, name[6] = '0' + (FONT_FIRST + g) / 10 % 10,
        name[7] = '0' + (FONT_FIRST + g) % 10;
        if(conv_find(c, name) < 0) {
            width[g] = 4;
            continue;
        }
        if(!(px = patch_pixels(c, name, &w, &h, &top))) ok = false;
        for(int16_t y = 0; ok && y < h; y++) {
            const int16_t row = top + y; // '.' and ',' sit low
            if(row < 0 || row >= FONT_H) continue;
            for(int16_t x = 0; x < w && x < 8; x++)
                if(px[y * w + x] >= 0 &&
                   bright(pal, px[y * w + x]) > DC(0.22)) // the letters, not their outline
                    font[g * FONT_H + row] |= 1 << x;
        }
        width[g] = w - 1; // the glyphs are outlined: one blank column is gap enough
        free(px);
    }
    if(ok) ok = conv_emit_named(c, "FZUI\0\0\0\0", out, size, false);
    free(out), free(pal);
    return ok;
}

bool conv_ui_lumps(conv_t* c) {
    uint8_t version[4];
    wr32(version, FZCONV_VERSION);
    return (CONV_TRACK("FZLUM"), fzlum(c)) && (CONV_TRACK("FZUI"), fzui(c)) &&
           conv_emit_named(c, "FZVER\0\0\0", version, 4, false); // last: a WAD cut short has none
}
