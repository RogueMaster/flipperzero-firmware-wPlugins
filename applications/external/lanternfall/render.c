// Duskwick for Flipper Zero: 1-bit renderer. Pure C, writes a 128x64 framebuffer.
#include "render.h"
#include "sprites.h"
#include <stdio.h>
#include <string.h>

enum {
    C_WHITE,
    C_BLACK,
    C_XOR
};
enum {
    B_FLIP = 1,
    B_VFLIP = 2,
    B_INVERT = 4,
    B_INK = 8,
    B_XOR = 16
};

static inline void px(uint8_t* fb, int x, int y, int c) {
    if((unsigned)x >= SCR_W || (unsigned)y >= SCR_H) return;
    uint8_t* b = &fb[y * 16 + (x >> 3)];
    uint8_t m = 1 << (x & 7);
    if(c == C_BLACK)
        *b |= m;
    else if(c == C_WHITE)
        *b &= ~m;
    else
        *b ^= m;
}

enum {
    OP_SET,
    OP_INK,
    OP_INKW,
    OP_XOR
};

// Applies one row of up to 16 pixels (bit 0 = leftmost) at screen x, a byte at a time.
static void row_op(uint8_t* fb, int x, int y, uint32_t ink, uint32_t mask, int op) {
    if((unsigned)y >= SCR_H || x <= -16 || x >= SCR_W) return;
    if(x < 0) ink >>= -x, mask >>= -x, x = 0;
    int b = x >> 3, sh = x & 7;
    ink <<= sh, mask <<= sh;
    uint8_t* row = fb + y * 16;
    for(int k = 0; k < 3 && b + k < 16; k++, ink >>= 8, mask >>= 8) {
        uint8_t i = (uint8_t)ink, m = (uint8_t)mask;
        switch(op) {
        case OP_SET:
            row[b + k] = (row[b + k] & ~m) | (i & m);
            break;
        case OP_INK:
            row[b + k] |= i;
            break;
        case OP_INKW:
            row[b + k] &= ~i;
            break;
        default:
            row[b + k] ^= i;
        }
    }
}

static void rect(uint8_t* fb, int x, int y, int w, int h, int c) {
    if(x < 0) w += x, x = 0;
    if(y < 0) h += y, y = 0;
    if(x + w > SCR_W) w = SCR_W - x;
    if(y + h > SCR_H) h = SCR_H - y;
    for(int j = y; j < y + h; j++)
        for(int xx = x; xx < x + w; xx += 16) {
            int n = x + w - xx < 16 ? x + w - xx : 16;
            uint32_t bits = (1u << n) - 1;
            if(c == C_XOR)
                row_op(fb, xx, j, bits, bits, OP_XOR);
            else
                row_op(fb, xx, j, c == C_BLACK ? bits : 0, bits, OP_SET);
        }
}
static void frame(uint8_t* fb, int x, int y, int w, int h) {
    rect(fb, x, y, w, 1, C_BLACK);
    rect(fb, x, y + h - 1, w, 1, C_BLACK);
    rect(fb, x, y, 1, h, C_BLACK);
    rect(fb, x + w - 1, y, 1, h, C_BLACK);
}
static void panel(uint8_t* fb, int x, int y, int w, int h) {
    rect(fb, x, y, w, h, C_WHITE);
    frame(fb, x, y, w, h);
}

static uint16_t rev(uint16_t v, int w) {
    uint16_t r = 0;
    for(int i = 0; i < w; i++)
        r |= ((v >> i) & 1) << (w - 1 - i);
    return r;
}

static void blit(uint8_t* fb, const Spr* s, int x, int y, int flags) {
    x -= s->ox, y -= s->oy;
    if(x >= SCR_W || y >= SCR_H || x + s->w <= 0 || y + s->h <= 0) return;
    for(int r = 0; r < s->h; r++) {
        int sr = (flags & B_VFLIP) ? s->h - 1 - r : r;
        uint32_t ink = s->ink[sr], mask = s->mask[sr] | ink;
        if(flags & B_FLIP) ink = rev(ink, s->w), mask = rev(mask, s->w);
        if(flags & B_XOR)
            row_op(fb, x, y + r, ink, ink, OP_XOR);
        else if(flags & B_INK)
            row_op(fb, x, y + r, ink, ink, (flags & B_INVERT) ? OP_INKW : OP_INK);
        else
            row_op(fb, x, y + r, (flags & B_INVERT) ? (mask & ~ink) : ink, mask, OP_SET);
    }
}

// ---------------------------------------------------------------- text

int fb_text_w(const char* s, int scale) {
    int n = (int)strlen(s);
    return n ? n * 4 * scale - scale : 0;
}

static void glyph(uint8_t* fb, int x, int y, char ch, int scale, int c) {
    if(ch < 32 || ch > 127) ch = '?';
    uint16_t g = FONT3x5[ch - 32];
    for(int gy = 0; gy < 5; gy++)
        for(int gx = 0; gx < 3; gx++)
            if(g >> (gy * 3 + gx) & 1)
                for(int sy = 0; sy < scale; sy++)
                    for(int sx = 0; sx < scale; sx++)
                        px(fb, x + gx * scale + sx, y + gy * scale + sy, c);
}

void fb_text(uint8_t* fb, int x, int y, const char* s, int scale, bool outline) {
    if(outline)
        for(const char* p = s; *p; p++) {
            int gx = x + (int)(p - s) * 4 * scale;
            for(int oy = -1; oy <= 1; oy++)
                for(int ox = -1; ox <= 1; ox++)
                    glyph(fb, gx + ox, y + oy, *p, scale, C_WHITE);
        }
    for(const char* p = s; *p; p++)
        glyph(fb, x + (int)(p - s) * 4 * scale, y, *p, scale, C_BLACK);
}

static void text_c(uint8_t* fb, int cx, int y, const char* s, int scale, bool outline) {
    fb_text(fb, cx - fb_text_w(s, scale) / 2, y, s, scale, outline);
}

static void upper(char* s) {
    for(; *s; s++)
        if(*s >= 'a' && *s <= 'z') *s -= 32;
}

// ---------------------------------------------------------------- lighting

typedef struct {
    int16_t x, y, r;
} Light;
#define MAX_LIGHT 20
static Light lights[MAX_LIGHT];
static int nlights;

static void add_light(int x, int y, int r) {
    if(nlights >= MAX_LIGHT || x < -r || y < -r || x > SCR_W + r || y > SCR_H + r) return;
    lights[nlights++] = (Light){x, y, r};
}

static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// Outside the light the picture turns to its negative, thinned like moonlight; the edges
// of each pool are dithered so lanterns glow. Light is sampled on a 2x2 grid to keep it cheap.
static uint8_t emap[SCR_H / 2][SCR_W / 2];

static void night_pass(uint8_t* fb, int dark) {
    if(dark <= 0) return;
    uint32_t inv[MAX_LIGHT];
    for(int i = 0; i < nlights; i++)
        inv[i] = (28u << 12) / (uint32_t)(lights[i].r * lights[i].r);
    for(int cy = 0; cy < SCR_H / 2; cy++) {
        int y = cy * 2 + 1;
        int idx[MAX_LIGHT], n = 0;
        for(int i = 0; i < nlights; i++)
            if(lights[i].y - lights[i].r <= y && lights[i].y + lights[i].r >= y) idx[n++] = i;
        for(int cx = 0; cx < SCR_W / 2; cx++) {
            int x = cx * 2 + 1, best = 0;
            for(int k = 0; k < n && best < 16; k++) {
                const Light* l = &lights[idx[k]];
                int dx = x - l->x, dy = y - l->y, r2 = l->r * l->r, d2 = dx * dx + dy * dy;
                if(d2 < r2) {
                    int v = (int)(((uint32_t)(r2 - d2) * inv[idx[k]]) >> 12);
                    if(v > best) best = v;
                }
            }
            if(best > 16) best = 16;
            emap[cy][cx] = (uint8_t)(dark * (16 - best) / 16);
        }
    }
    for(int y = 0; y < SCR_H; y++) {
        uint8_t* row = fb + y * 16;
        const uint8_t* er = emap[y >> 1];
        const uint8_t* bay = BAYER[y & 3];
        for(int bx = 0; bx < 16; bx++) {
            uint8_t orig = row[bx], dm = 0, mm = 0;
            for(int k = 0; k < 8; k++) {
                int x = bx * 8 + k, e = er[x >> 1];
                if(e <= bay[x & 3]) continue;
                dm |= 1 << k;
                // dusk only darkens; full dark shows a thin moonlit negative
                if(e >= 12 && (orig >> k & 1) && ((x ^ y) & 1) && ((x + y) & 2)) mm |= 1 << k;
            }
            row[bx] = (uint8_t)((orig & ~dm) | (dm & ~mm));
        }
    }
}

// ---------------------------------------------------------------- world

#define CW 21
#define CH 13
static uint8_t tc[CH][CW]; // tile kind, and in the top two bits what the ground there is
static int tcx, tcy; // world tile of tc[0][0]
enum {
    G_GRASS = 0 << 6,
    G_SNOW = 1 << 6,
    G_DUNE = 2 << 6
};

static uint8_t look(const Game* g, int x, int y) {
    int reg = x < 0 || y < 0 ? R_VALE : region_at(g->seed, x, y);
    return world_tile(g->seed, x, y) | (reg == R_FROST ? G_SNOW : reg == R_SUN ? G_DUNE : G_GRASS);
}

// The island never changes, only the view: a step scrolls the cache and looks up one new row or column.
static void cache_tiles(const Game* g, int nx, int ny) {
    static uint32_t seed;
    static bool ok;
    int dx = nx - tcx, dy = ny - tcy;
    if(ok && seed == g->seed && !dx && !dy) return;
    bool near = ok && seed == g->seed && dx >= -2 && dx <= 2 && dy >= -2 && dy <= 2;
    static uint8_t old[CH][CW];
    memcpy(old, tc, sizeof(tc));
    for(int j = 0; j < CH; j++)
        for(int i = 0; i < CW; i++) {
            int oi = i + dx, oj = j + dy;
            tc[j][i] = near && oi >= 0 && oj >= 0 && oi < CW && oj < CH ? old[oj][oi] :
                                                                          look(g, nx + i, ny + j);
        }
    tcx = nx, tcy = ny, seed = g->seed, ok = true;
}

static uint8_t tile_g(const Game* g, int x, int y) {
    int i = x - tcx, j = y - tcy;
    return i >= 0 && j >= 0 && i < CW && j < CH ? tc[j][i] : look(g, x, y);
}
static uint8_t tile(const Game* g, int x, int y) {
    return g->dun ? dun_tile(x, y) : tile_g(g, x, y) & 63;
}

static bool pathlike(uint8_t t) {
    return t == T_PATH || t == T_PLAZA || t == T_WELL || t == T_STALL || t == T_BOARD ||
           t == T_BENCH || t == T_ROAD || t == T_BRIDGE || t == T_DOOR;
}
static bool wet(uint8_t t) {
    return t == T_WATER || t == T_DEEP || t == T_BRIDGE;
}

static const Spr* const GRASS[4] = {&SPR_GRASS0, &SPR_GRASS1, &SPR_GRASS2, &SPR_GRASS3};

// Opaque 8x8 tile, rows rotated by `shift` for flowing water.
static void blit_tile(uint8_t* fb, const Spr* s, int x, int y, int shift) {
    for(int r = 0; r < 8; r++) {
        uint32_t ink = s->ink[r];
        int sh = ((shift + (r >> 2)) % 8 + 8) % 8;
        if(sh) ink = ((ink << sh) | (ink >> (8 - sh))) & 0xff;
        row_op(fb, x, y + r, ink, 0xff, OP_SET);
    }
}

static void ground(uint8_t* fb, const Game* g, int wx, int wy, int sx, int sy) {
    uint8_t t = tile(g, wx, wy);
    uint32_t h = lf_hash(g->seed, wx, wy, 11);
    uint32_t tk = g->tick;
    switch(t) {
    case T_DEEP:
        blit_tile(fb, &SPR_DEEP, sx, sy, (int)(tk / 10) + (wy & 1) * 3);
        break;
    case T_WATER: {
        blit_tile(fb, &SPR_WATER, sx, sy, (int)(tk / 8) + (int)(h & 7));
        // shore lines where the water meets land
        if(!wet(tile(g, wx, wy - 1)))
            for(int i = 0; i < 8; i++)
                px(fb, sx + i, sy, C_BLACK),
                    px(fb, sx + i, sy + 1, (i + tk / 6) % 4 ? C_WHITE : C_BLACK);
        if(!wet(tile(g, wx, wy + 1)))
            for(int i = 0; i < 8; i++)
                px(fb, sx + i, sy + 7, C_BLACK);
        if(!wet(tile(g, wx - 1, wy)))
            for(int i = 0; i < 8; i++)
                px(fb, sx, sy + i, C_BLACK);
        if(!wet(tile(g, wx + 1, wy)))
            for(int i = 0; i < 8; i++)
                px(fb, sx + 7, sy + i, C_BLACK);
        if(g->rain) { // ripples
            uint32_t rh = lf_hash(g->seed, wx, wy, tk / 6);
            if(rh % (8 - g->rain * 2) == 0) {
                int rx = sx + 2 + (rh >> 8) % 4, ry = sy + 2 + (rh >> 12) % 4;
                px(fb, rx - 1, ry, C_BLACK), px(fb, rx + 1, ry, C_BLACK),
                    px(fb, rx, ry - 1, C_BLACK), px(fb, rx, ry + 1, C_BLACK);
            }
        }
        break;
    }
    case T_SAND:
        blit_tile(fb, h & 1 ? &SPR_SAND1 : &SPR_SAND0, sx, sy, 0);
        break;
    case T_TALL: {
        int sway = g->rain >= 2 ? ((tk / 6 + wx) & 1) : ((tk / 16 + wx + wy) % 4 == 0);
        blit_tile(fb, &SPR_GRASS3, sx, sy, 0);
        blit(fb, &SPR_TALL, sx - sway, sy, B_INK);
        break;
    }
    case T_FLOWER:
        blit_tile(fb, h & 1 ? &SPR_FLOWER1 : &SPR_FLOWER0, sx, sy, 0);
        break;
    case T_PATH:
    case T_PLAZA:
    case T_WELL:
    case T_STALL:
    case T_BOARD:
    case T_BENCH:
    case T_ROAD:
        blit_tile(
            fb,
            t == T_PATH ? (h & 1 ? &SPR_PATH1 : &SPR_PATH0) :
            t == T_ROAD ? (h & 1 ? &SPR_ROAD1 : &SPR_ROAD0) :
                          &SPR_PLAZA,
            sx,
            sy,
            0);
        if(!pathlike(tile(g, wx, wy - 1)))
            for(int i = 0; i < 8; i += 2)
                px(fb, sx + i + (wx & 1), sy, C_BLACK);
        if(!pathlike(tile(g, wx, wy + 1)))
            for(int i = 0; i < 8; i += 2)
                px(fb, sx + i + (wx & 1), sy + 7, C_BLACK);
        if(!pathlike(tile(g, wx - 1, wy)))
            for(int i = 0; i < 8; i += 2)
                px(fb, sx, sy + i + (wy & 1), C_BLACK);
        if(!pathlike(tile(g, wx + 1, wy)))
            for(int i = 0; i < 8; i += 2)
                px(fb, sx + 7, sy + i + (wy & 1), C_BLACK);
        break;
    case T_FARM:
        blit_tile(fb, &SPR_FARM, sx, sy, 0);
        break;
    case T_CROP:
        blit_tile(fb, &SPR_FARM, sx, sy, 0);
        blit(fb, &SPR_CROP, sx, sy, B_INK);
        break;
    case T_BRIDGE: {
        uint8_t l = tile(g, wx - 1, wy), rt = tile(g, wx + 1, wy);
        bool across = l == T_BRIDGE || l == T_ROAD || rt == T_BRIDGE || rt == T_ROAD;
        blit_tile(fb, across ? &SPR_BRIDGEH : &SPR_BRIDGEV, sx, sy, 0);
        break;
    }
    case T_ICE:
        if((h & 3) < 2)
            blit_tile(fb, &SPR_ICE, sx, sy, 0);
        else
            rect(fb, sx, sy, 8, 8, C_WHITE);
        if(wet(tile(g, wx, wy + 1))) rect(fb, sx, sy + 7, 8, 1, C_BLACK);
        break;
    case T_BOG:
        blit_tile(fb, &SPR_BOG, sx, sy, 0);
        if((tk / 8 + h) % 40 < 3) // a bubble
            px(fb, sx + 2 + (h >> 8) % 4, sy + 3, C_BLACK),
                px(fb, sx + 3 + (h >> 8) % 4, sy + 2, C_BLACK);
        break;
    case T_REED: {
        blit_tile(fb, &SPR_BOG, sx, sy, 0);
        blit(fb, &SPR_REED, sx - ((tk / 14 + wx) % 5 == 0), sy, B_INK);
        break;
    }
    case D_VOID:
        rect(fb, sx, sy, 8, 8, C_BLACK);
        break;
    case D_WALL:
    case D_TORCH:
        blit_tile(fb, tile(g, wx, wy + 1) >= D_FLOOR ? &SPR_DWALL : &SPR_DTOP, sx, sy, 0);
        break;
    case D_FLOOR:
    case D_PILLAR:
    case D_CHEST:
    case D_OPEN:
    case D_GATE:
        if((h & 7) == 0)
            blit_tile(fb, &SPR_DFLOOR1, sx, sy, 0);
        else if((h & 7) < 4)
            blit_tile(fb, &SPR_DFLOOR0, sx, sy, 0);
        else
            rect(fb, sx, sy, 8, 8, C_WHITE);
        break;
    case D_BONES:
        blit_tile(fb, &SPR_DBONES, sx, sy, 0);
        break;
    case D_SPIKE:
        blit_tile(fb, spike_up(g, wx, wy) ? &SPR_SPIKE1 : &SPR_SPIKE0, sx, sy, 0);
        break;
    case D_STAIRS:
        blit_tile(fb, &SPR_STAIRS, sx, sy, 0);
        break;
    default: { // mostly bare so creatures read against it
        uint8_t kind = g->dun ? G_GRASS : tile_g(g, wx, wy) & 0xc0;
        if((h & 7) >= 3)
            rect(fb, sx, sy, 8, 8, C_WHITE);
        else if(kind == G_SNOW)
            blit_tile(fb, h & 1 ? &SPR_SNOW1 : &SPR_SNOW0, sx, sy, 0);
        else if(kind == G_DUNE)
            blit_tile(fb, h & 1 ? &SPR_DUNE1 : &SPR_DUNE0, sx, sy, 0);
        else
            blit_tile(fb, GRASS[h & 3], sx, sy, 0);
    }
    }
}

static void prop(uint8_t* fb, const Game* g, int wx, int wy, int sx, int sy, int dark) {
    uint8_t t = tile(g, wx, wy);
    uint32_t tk = g->tick;
    if((g->flags & FL_ROADS) && t != T_ROAD && !g->dun && !tile_blocks(t) && t != T_BRIDGE &&
       tile(g, wx, wy + 1) == T_ROAD &&
       lf_hash(g->seed, wx, wy, 13) % 7 == 0) { // the shared light
        blit(fb, &SPR_LANTERN0, sx, sy - 4, 0);
        if(dark) add_light(sx + 4, sy - 1, 20);
        return;
    }
    switch(t) {
    case T_TREE:
    case T_PINE:
    case T_SPINE:
    case T_DEAD:
    case T_ROCK:
    case T_BUSH:
    case T_CACTUS:
    case T_MUSH:
        if(!tile_spent(g, wx, wy)) break;
        if(t == T_ROCK)
            blit(fb, &SPR_RUBBLE, sx, sy, 0);
        else if(t != T_BUSH && t != T_MUSH && t != T_CACTUS)
            blit(fb, &SPR_STUMP, sx, sy, 0);
        return;
    }
    switch(t) {
    case T_SPINE:
        blit(fb, &SPR_SPINE, sx, sy - 2, 0);
        break;
    case T_CACTUS:
        blit(fb, &SPR_CACTUS, sx, sy - 2, 0);
        break;
    case T_DEAD:
        blit(fb, &SPR_DEAD, sx, sy - 2, 0);
        break;
    case T_MUSH:
        blit(fb, &SPR_MUSH, sx, sy, 0);
        break;
    case T_RUIN:
        blit(fb, &SPR_RUIN, sx, sy - 2, 0);
        break;
    case T_DOOR:
        blit(fb, &SPR_DOOR, sx, sy - 2, 0);
        if(dark && (tk / 5 + wx) % 9) add_light(sx + 4, sy + 6, 13); // something in there is awake
        break;
    case T_BENCH:
        blit(fb, &SPR_BENCH, sx, sy - 2, 0);
        break;
    case D_TORCH: {
        uint32_t f = lf_hash(wx, wy, tk / 3, 2);
        if(tile(g, wx, wy + 1) >= D_FLOOR)
            blit(fb, (f & 1) ? &SPR_TORCH0 : &SPR_TORCH1, sx, sy, 0);
        add_light(sx + 4, sy + 7, 21 + (int)(f >> 8) % 3);
        break;
    }
    case D_PILLAR:
        blit(fb, &SPR_PILLAR, sx, sy - 4, 0);
        break;
    case D_CHEST:
        blit(fb, &SPR_CHEST, sx, sy, 0);
        if((tk / 4 + wx * 3) % 16 == 0) px(fb, sx + 6, sy, C_XOR), px(fb, sx + 7, sy + 1, C_XOR);
        break;
    case D_OPEN:
        blit(fb, &SPR_CHESTOPEN, sx, sy, 0);
        break;
    case D_GATE:
        blit(fb, &SPR_GATE, sx, sy - 2, 0);
        break;
    case T_TREE:
        blit(fb, &SPR_TREE, sx, sy - 2, 0);
        break;
    case T_PINE:
        blit(fb, &SPR_PINE, sx, sy - 2, 0);
        break;
    case T_BUSH:
        blit(fb, &SPR_BUSH, sx, sy, 0);
        break;
    case T_ROCK:
        blit(fb, &SPR_ROCK, sx, sy, 0);
        break;
    case T_FENCE:
        blit(fb, &SPR_FENCE, sx, sy, 0);
        break;
    case T_WELL:
        blit(fb, &SPR_WELL, sx, sy, 0);
        break;
    case T_STALL:
        blit(fb, &SPR_STALL, sx, sy - 2, 0);
        break;
    case T_BOARD: {
        blit(fb, &SPR_BOARD, sx, sy - 2, 0);
        if(!g->q_active || quest_have(g) >= g->q_need)
            blit(fb, &SPR_ALERT, sx + 2, sy - 11 + (int)((tk / 6) & 1), 0);
        break;
    }
    case T_LANTERN: {
        uint32_t f = lf_hash(wx, wy, tk / 3, 2);
        blit(fb, (f & 3) ? &SPR_LANTERN0 : &SPR_LANTERN1, sx, sy - 4, 0);
        if(dark) add_light(sx + 4, sy - 1, 25 + (int)(f >> 8) % 3);
        break;
    }
    case T_HOUSE: {
        if(tile(g, wx - 1, wy) == T_HOUSE || tile(g, wx, wy - 1) == T_HOUSE) break;
        bool tea = lf_hash(g->seed, wx, wy, 5) & 1;
        blit(fb, tea ? &SPR_TEAHOUSE : &SPR_HOUSE, sx, sy, 0);
        if(!tea) // chimney smoke
            for(int k = 0; k < 3; k++) {
                int ph = (int)((tk + k * 23 + (wx * 7)) % 69);
                int py = sy - 1 - ph / 4, pxx = sx + 11 + ((ph / 10 + k) % 3) - 1 + ph / 23;
                if(ph < 46) {
                    px(fb, pxx, py, C_BLACK);
                    if(ph < 20) px(fb, pxx + 1, py, C_BLACK);
                }
            }
        if(dark >= 8) {
            if(tea)
                add_light(sx + 8, sy + 12, 12);
            else
                add_light(sx + 4, sy + 9, 9), add_light(sx + 12, sy + 9, 9);
        }
        break;
    }
    }
}

static void hp_bar(uint8_t* fb, int x, int y, int hp, int maxhp) {
    if(hp >= maxhp || maxhp <= 0) return;
    rect(fb, x - 1, y - 1, 10, 3, C_WHITE);
    rect(fb, x, y, hp * 8 / maxhp + 1, 1, C_BLACK);
}

static void draw_hero(uint8_t* fb, const Game* g, int sx, int sy) {
    const Ent* p = &g->pl;
    if(g->inv && (g->tick & 2)) return;
    int fr = p->mv ? (p->anim & 1) : 0;
    const Spr* s;
    int fl = 0;
    switch(p->face) {
    case F_UP:
        s = fr ? &SPR_PL_U1 : &SPR_PL_U0;
        break;
    case F_LEFT:
        s = fr ? &SPR_PL_R1 : &SPR_PL_R0, fl = B_FLIP;
        break;
    case F_RIGHT:
        s = fr ? &SPR_PL_R1 : &SPR_PL_R0;
        break;
    default:
        s = fr ? &SPR_PL_D1 : &SPR_PL_D0;
    }
    int bob = (!p->mv && (g->tick / 12) % 2) ? 0 : 0;
    blit(fb, s, sx, sy - 2 + bob, fl);
}

static void draw_slash(uint8_t* fb, const Game* g, int sx, int sy) {
    if(g->swing < 2 || g->swing > 5) return;
    static const int8_t DX[4] = {0, 0, -1, 1}, DY[4] = {1, -1, 0, 0};
    int f = g->pl.face, x = sx + DX[f] * 7, y = sy + DY[f] * 7 - 1;
    const Spr* s = (f == F_LEFT || f == F_RIGHT) ? &SPR_SLASH_R : &SPR_SLASH_D;
    int fl = (f == F_LEFT ? B_FLIP : 0) | (f == F_UP ? B_VFLIP : 0);
    blit(fb, s, x, y, fl | B_XOR);
    if(g->swing == 4 || g->swing == 3)
        blit(
            fb, s, x + (f == F_RIGHT) - (f == F_LEFT), y + (f == F_DOWN) - (f == F_UP), fl | B_XOR);
}

static void draw_pet(uint8_t* fb, const Game* g, const Ent* e, int kind, int sx, int sy) {
    static const Spr* const PET[PET_COUNT] = {
        &SPR_FOX0, &SPR_FOX0, &SPR_HARE, &SPR_FROG, &SPR_LIZARD, &SPR_OWL};
    static const uint8_t TALL[PET_COUNT] = {7, 7, 8, 6, 6, 9};
    if(kind < 0 || kind >= PET_COUNT) return;
    bool step = e->mv && (e->mv & 2);
    int hop = kind == PET_OWL ? 3 + (int)(g->tick / 8 & 1) : step && kind != PET_FOX ? 2 : 0;
    const Spr* s = kind == PET_FOX && step ? &SPR_FOX1 : PET[kind];
    blit(fb, s, sx - (s->w > 10), sy + 8 - TALL[kind] - hop, e->face == F_LEFT ? B_FLIP : 0);
    if(kind == PET_OWL) add_light(sx + 4, sy, 18);
}

static void draw_boss(uint8_t* fb, const Game* g, const Ent* e, int sx, int sy) {
    static const Spr* const B[N_DOOR][2] = {
        {&SPR_WARDEN0, &SPR_WARDEN1},
        {&SPR_BROOD0, &SPR_BROOD1},
        {&SPR_MOTHER0, &SPR_MOTHER1},
        {&SPR_FROSTMAW0, &SPR_FROSTMAW1},
        {&SPR_SANDKING0, &SPR_SANDKING1},
        {&SPR_EATER0, &SPR_EATER1}};
    int d = e->type - E_BOSS, slow = e->hp * 2 < e->maxhp ? 5 : 9;
    int fr = e->state == S_WIND ? 1 : (int)(g->tick / slow & 1);
    if(d == 0 && e->state != S_WIND) fr = 0; // the Warden only lifts his arms to strike
    int shake = e->state == S_WIND ? ((g->tick & 1) ? 1 : -1) : 0;
    int lift = e->state == S_WIND && e->steps == A_LEAP ? (e->timer < 8 ? 8 - e->timer : 0) : 0;
    if(d == 0 && e->state != S_WIND) lift = (int)(g->tick / 12 & 1);
    if(d == DEEP) lift = (int)(g->tick / 9 % 3), add_light(sx + 8, sy + 6, 15);
    blit(
        fb,
        B[d][fr],
        sx + 1 + shake,
        sy + 1 - lift,
        (e->face == F_LEFT ? B_FLIP : 0) | (e->flash ? B_INVERT : 0));
    if(e->state == S_WIND) blit(fb, &SPR_ALERT, sx + 7, sy - 11 - lift, 0);
    if(e->state == S_STUN)
        for(int k = 0; k < 3; k++) {
            int a = (int)(g->tick / 2 + k * 5) % 15;
            px(fb, sx + 1 + a, sy - 3 + (a > 4 && a < 10 ? -1 : 0), C_XOR);
            px(fb, sx + 2 + a, sy - 3 + (a > 4 && a < 10 ? -1 : 0), C_XOR);
        }
}

// The ground a blow is about to land on, blinking faster as it comes.
static void draw_tele(uint8_t* fb, const Game* g, int cx, int cy) {
    if(!g->tele.t || (g->tele.t < 9 && (g->tick & 1))) return;
    for(int ty = cy >> 3; ty <= (cy >> 3) + 8; ty++)
        for(int tx = cx >> 3; tx <= (cx >> 3) + 16; tx++) {
            if(!tele_hits(&g->tele, tx, ty) || dun_tile(tx, ty) < D_FLOOR) continue;
            for(int y = 0; y < 8; y++) // diagonal hatching, creeping
                row_op(
                    fb,
                    tx * 8 - cx,
                    ty * 8 - cy + y,
                    (0x1111u << ((g->tick / 2 + 64 - y) & 3)) & 0xff,
                    0xff,
                    OP_INK);
        }
}

static void draw_shots(uint8_t* fb, const Game* g, int cx, int cy) {
    for(int i = 0; i < MAX_SHOT; i++) {
        const Shot* s = &g->shots[i];
        if(!s->life) continue;
        blit(fb, s->kind == E_BROOD ? &SPR_WEB : &SPR_ORB, s->x - 2 - cx, s->y - 2 - cy, 0);
        add_light(s->x - cx, s->y - cy, 9);
    }
}

static void draw_line(uint8_t* fb, int x0, int y0, int x1, int y1) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, err = dx + dy;
    for(;;) {
        px(fb, x0, y0, C_BLACK);
        if(x0 == x1 && y0 == y1) return;
        int e2 = 2 * err;
        if(e2 >= dy) err += dy, x0 += x0 < x1 ? 1 : -1;
        if(e2 <= dx) err += dx, y0 += y0 < y1 ? 1 : -1;
    }
}

static void draw_fishing(uint8_t* fb, const Game* g, int cx, int cy, int hx, int hy) {
    if(!g->fish_st) return;
    int x = g->fish_x * TILE + 4 - cx, y = g->fish_y * TILE + 4 - cy;
    bool bite = g->fish_st == 2;
    y += bite ? 2 + (int)(g->tick & 1) : (int)(g->tick / 10 & 1);
    draw_line(fb, hx + (x > hx ? 8 : 0), hy - 1, x, y - 2);
    blit(fb, &SPR_BOBBER, x - 2, y - 2, 0);
    if(bite) blit(fb, &SPR_BANG, hx + 3, hy - 12, 0);
}

static void draw_ent(uint8_t* fb, const Game* g, const Ent* e, int i, int sx, int sy) {
    if(ent_big(e)) {
        draw_boss(fb, g, e, sx, sy);
        return;
    }
    int fr = e->mv ? (e->anim & 1) : (int)((g->tick / 10 + i) & 1);
    int fl = e->face == F_LEFT ? B_FLIP : 0;
    int inv = e->flash ? B_INVERT : 0;
    int shake =
        e->state == S_WIND || (e->state == S_CHARGE && e->timer) ? ((g->tick & 1) ? 1 : -1) : 0;
    switch(e->type) {
    case E_SLIME:
        blit(fb, (e->mv || fr) ? &SPR_SLIME1 : &SPR_SLIME0, sx + shake, sy, inv);
        break;
    case E_WOLF:
        blit(fb, fr ? &SPR_WOLF1 : &SPR_WOLF0, sx - 1 + shake, sy, fl | inv);
        break;
    case E_BOAR:
        blit(fb, fr ? &SPR_BOAR1 : &SPR_BOAR0, sx - 1 + shake, sy, fl | inv);
        if(e->state == S_CHARGE && !e->timer && (g->tick & 1)) { // dust behind a charging boar
            px(fb, sx + 4 - e->dx * 7, sy + 7 - e->dy * 3, C_BLACK);
            px(fb, sx + 3 - e->dx * 9, sy + 6 - e->dy * 5, C_BLACK);
        }
        break;
    case E_SHADE: {
        if(e->state == S_FADE && (g->tick & 1)) return;
        int bob = (int)((g->tick / 6 + i) % 4);
        bob = bob == 3 ? 1 : bob > 1 ? 1 : 0;
        blit(
            fb, fr ? &SPR_SHADE1 : &SPR_SHADE0, sx + shake, sy - 3 - bob, e->flash ? 0 : B_INVERT);
        break;
    }
    case E_BAT:
        blit(
            fb,
            (g->tick / 3 + i) & 1 ? &SPR_BAT1 : &SPR_BAT0,
            sx - 1 + shake,
            sy - 3 + (int)((g->tick / 5 + i) & 1),
            inv);
        break;
    case E_SKEL:
        blit(fb, fr ? &SPR_SKEL1 : &SPR_SKEL0, sx + shake, sy - 2, fl | inv);
        break;
    case E_SPIDER:
        blit(fb, fr ? &SPR_SPIDER1 : &SPR_SPIDER0, sx - 1 + shake, sy, inv);
        break;
    case E_TOAD:
        blit(fb, e->mv ? &SPR_TOAD1 : &SPR_TOAD0, sx + shake, sy - (e->mv > 2 ? 3 : 0), inv);
        break;
    case E_SCORP:
        blit(fb, fr ? &SPR_SCORP1 : &SPR_SCORP0, sx - 1 + shake, sy, fl | inv);
        break;
    case E_YETI:
        blit(fb, fr ? &SPR_YETI1 : &SPR_YETI0, sx - 1 + shake, sy - 2, fl | inv);
        break;
    case E_WISP:
        blit(
            fb,
            fr ? &SPR_WISP1 : &SPR_WISP0,
            sx + shake,
            sy - 2 - (int)((g->tick / 7 + i) & 1),
            inv);
        add_light(sx + 4, sy + 2, 11);
        break;
    case E_CRITTER:
        draw_pet(fb, g, e, e->seed, sx, sy);
        return;
    case E_VILLAGER: {
        if(e->seed >= 0xff00) { // someone with a tale to tell
            int n = e->seed & 15;
            blit(fb, n == N_MAREN ? &SPR_ELDER : &SPR_HOODED, sx, sy - 2, 0);
            if(tale_wants(g, n)) blit(fb, &SPR_ALERT, sx + 3, sy - 12 + (int)(g->tick / 6 & 1), 0);
            return;
        }
        bool alt = e->seed & 1;
        const Spr* s = alt ? (fr && e->mv ? &SPR_VIL2_D1 : &SPR_VIL2_D0) :
                             (fr && e->mv ? &SPR_VIL_D1 : &SPR_VIL_D0);
        blit(fb, s, sx, sy - 2, 0);
        return;
    }
    }
    if(e->state == S_WIND || (e->state == S_CHARGE && e->timer))
        blit(fb, &SPR_ALERT, sx + 3, sy - 12, 0);
    if(e->state == S_STUN) { // circling stars
        int a = (int)(g->tick / 3) % 4;
        static const int8_t SX[4] = {0, 3, 6, 3}, SY[4] = {0, -1, 0, 1};
        px(fb, sx + 1 + SX[a], sy - 4 + SY[a], C_XOR);
        px(fb, sx + 1 + SX[(a + 2) % 4], sy - 4 + SY[(a + 2) % 4], C_XOR);
    }
    hp_bar(fb, sx, sy - (e->type == E_SHADE ? 7 : 4), e->hp, e->maxhp);
}

static void draw_num(uint8_t* fb, int x, int y, int v, bool crit) {
    char b[8];
    snprintf(b, sizeof(b), crit ? "%d!" : "%d", v);
    fb_text(fb, x - fb_text_w(b, 1) / 2 + 2, y, b, 1, true);
}

static void draw_parts(uint8_t* fb, const Game* g, int cx, int cy, int dark) {
    for(int i = 0; i < MAX_PART; i++) {
        const Part* p = &g->parts[i];
        if(!p->kind) continue;
        int x = p->x / 4 - cx, y = p->y / 4 - cy;
        switch(p->kind) {
        case P_NUM:
            draw_num(fb, x, y, p->val, false);
            break;
        case P_CRIT:
            draw_num(fb, x, y, p->val, true);
            break;
        case P_SPARK:
            blit(fb, &SPR_SPARK, x, y, B_XOR);
            if(dark) add_light(x + 2, y + 2, 9);
            break;
        case P_POOF: {
            int r = (10 - p->life) / 2 + 2;
            static const int8_t DX[8] = {2, 1, 0, -1, -2, -1, 0, 1},
                                DY[8] = {0, 1, 2, 1, 0, -1, -2, -1};
            for(int k = 0; k < 8; k++)
                px(fb, x + DX[k] * r / 2, y + DY[k] * r / 2, C_XOR);
            break;
        }
        case P_HEART:
            blit(fb, &SPR_HEART, x, y, 0);
            break;
        case P_COIN: {
            char b[8];
            snprintf(b, sizeof(b), "+%d", p->val);
            blit(fb, &SPR_COIN, x - 4, y - 1, 0);
            fb_text(fb, x + 3, y, b, 1, true);
            break;
        }
        case P_WORD: {
            char b[16];
            snprintf(b, sizeof(b), "+%d %s", p->val >> 4, MAT_NAME[(p->val & 15) % M_COUNT]);
            upper(b);
            fb_text(fb, x - fb_text_w(b, 1) / 2 + 4, y, b, 1, true);
            break;
        }
        case P_RING: { // two rings running outwards
            int rr = p->val * (9 - p->life) / 8;
            for(int q = 0; q < 2; q++, rr -= 3)
                for(int k = 0; k <= rr; k++) { // a square ring, as the blow covers whole tiles
                    px(fb, x - k, y - rr, C_XOR), px(fb, x + k, y - rr, C_XOR);
                    px(fb, x - k, y + rr, C_XOR), px(fb, x + k, y + rr, C_XOR);
                    px(fb, x - rr, y - k, C_XOR), px(fb, x - rr, y + k, C_XOR);
                    px(fb, x + rr, y - k, C_XOR), px(fb, x + rr, y + k, C_XOR);
                }
            break;
        }
        case P_LEAF:
            px(fb, x, y, C_BLACK), px(fb, x + 1, y, C_BLACK);
            break;
        }
    }
}

static void draw_rain(uint8_t* fb, const Game* g) {
    int n = g->rain * 14;
    int slant = g->rain == 3 ? 2 : 3; // storms blow harder
    for(int i = 0; i < n; i++) {
        uint32_t h = lf_hash(0x5eed, i, 0, 7);
        int land = 6 + (int)((h >> 16) % 58);
        int y = (int)(((h >> 8) % 80 + g->tick * 4) % 80) - 8;
        int x0 = (int)(h % 170);
        if(y < land) {
            for(int k = 0; k < 3; k++)
                px(fb, x0 - (y + k) / slant, y + k, C_XOR);
        } else if(y < land + 5) {
            int x = x0 - land / slant;
            px(fb, x - 1, land, C_XOR), px(fb, x + 1, land, C_XOR);
            if(y < land + 2) px(fb, x, land - 1, C_XOR);
        }
    }
}

// Snow drifts, sand is driven flat, and on the marsh the mist lies in banks.
static void draw_snow(uint8_t* fb, const Game* g) {
    int n = 14 + g->rain * 16;
    for(int i = 0; i < n; i++) {
        uint32_t h = lf_hash(0x5a0e, i, 0, 7);
        int fall =
            (int)((h >> 8) % 72 + g->tick / (1 + (h >> 20 & 1)) * (g->rain == 3 ? 2 : 1)) % 72;
        int sway = (int)((g->tick / 6 + (h >> 16)) % 8);
        int x = (int)((h % 150 + (g->rain > 1 ? g->tick : 0)) % 150) - 10 +
                (sway > 4 ? 8 - sway : sway);
        px(fb, x, fall - 4, C_XOR);
        if(h >> 24 & 1) px(fb, x + 1, fall - 4, C_XOR);
    }
}
static void draw_sand(uint8_t* fb, const Game* g) {
    for(int i = 0; i < g->rain * 13; i++) {
        uint32_t h = lf_hash(0x5a4d, i, 0, 7);
        int x = 140 - (int)((h % 160 + g->tick * (4 + (h >> 16 & 3))) % 160),
            len = 3 + (h >> 20) % 6;
        int y = (int)((h >> 8) % 64);
        for(int k = 0; k < len; k++)
            px(fb, x + k, y + (k > len / 2), C_XOR);
    }
}
static void draw_mist(uint8_t* fb, const Game* g, int cx, int cy) {
    for(int y = 0; y < SCR_H; y++)
        for(int b = 0; b < 16; b++) {
            int wx = cx + b * 8 + (int)(g->tick / 5), wy = cy + y;
            int a = (wx + wy) & 127, c = (wx / 2 - wy * 2) & 127; // two slow waves
            int v = (a < 64 ? a : 127 - a) + (c < 64 ? c : 127 - c);
            if(v > 74) fb[y * 16 + b] &= (y & 1) ? 0xaa : v > 100 ? 0x55 : 0xdd;
        }
}

// ---------------------------------------------------------------- HUD

static void hud(uint8_t* fb, const Game* g) {
    // health
    panel(fb, -1, -1, 46, 9);
    blit(fb, &SPR_HEART, 1, 1, 0);
    frame(fb, 8, 2, 24, 5);
    int w = g->pl.maxhp ? g->pl.hp * 22 / g->pl.maxhp : 0;
    rect(fb, 9, 3, w, 3, C_BLACK);
    if(g->pl.hp * 4 <= g->pl.maxhp && (g->tick & 4))
        rect(fb, 9, 3, w, 3, C_WHITE); // low health blink
    char b[16];
    snprintf(b, sizeof(b), "L%d", g->lvl);
    fb_text(fb, 34, 2, b, 1, false);
    // coins, time of day, weather
    snprintf(b, sizeof(b), "%d", g->coins);
    int tw = fb_text_w(b, 1);
    bool drop = g->rain && !g->dun;
    int x0 = SCR_W - tw - 9 - 9 - (drop ? 7 : 0);
    panel(fb, x0 - 2, -1, SCR_W - x0 + 3, 9);
    blit(fb, game_is_night(g) ? &SPR_MOON : &SPR_SUN, x0, 0, 0);
    if(drop) blit(fb, &SPR_DROP, x0 + 8, 1, 0);
    blit(fb, &SPR_COIN, SCR_W - tw - 7, 1, 0);
    fb_text(fb, SCR_W - tw - 1, 2, b, 1, false);
    // quest tracker
    if(g->q_active) {
        char q[24];
        quest_brief(g, q, sizeof(q));
        upper(q);
        fb_text(fb, 1, 11, q, 1, true);
    }
    if(g->pois || g->slow) fb_text(fb, 1, 18, g->pois ? "POISONED" : "WEBBED", 1, true);
    if(g->dkey) fb_text(fb, 115, 11, "KEY", 1, true);
    if(g->boss >= 0 && g->ents[g->boss].type >= E_BOSS &&
       dun_room_at(g->pl.x, g->pl.y) == dun_boss) {
        const Ent* e = &g->ents[g->boss];
        char n[24];
        snprintf(n, sizeof(n), "%s", MON_NAME[e->type]);
        upper(n);
        int nw = fb_text_w(n, 1);
        panel(fb, 6, 56, 116, 9);
        fb_text(fb, 9, 58, n, 1, false);
        frame(fb, 13 + nw, 58, 106 - nw, 5);
        rect(fb, 14 + nw, 59, (104 - nw) * e->hp / (e->maxhp ? e->maxhp : 1), 3, C_BLACK);
    }
    int gx, gy;
    if(!g->dun && g->ui == UI_PLAY && (g->opt & OPT_GUIDE) && game_goal(g, g->track, &gx, &gy)) {
        // which way the tale leads: a pointer at the edge of the view
        int dx = gx - g->pl.x, dy = gy - g->pl.y, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        if(ax > 8 || ay > 4) {
            int t = ax * 22 > ay * 54 ? ax * 256 / 54 :
                                        ay * 256 / 22; // onto the frame of the view
            int x = 64 + dx * 256 / t, y = 34 + dy * 256 / t, sx = dx > 0 ? 1 : -1,
                sy = dy > 0 ? 1 : -1;
            int ox = ax * 5 >= ay * 2 ? sx : 0, oy = ay * 5 >= ax * 2 ? sy : 0;
            if(g->tick / 8 & 1) x += ox, y += oy;
            rect(fb, x - 2, y - 2, 5, 5, C_WHITE);
            rect(fb, x + ox * 2 - 1, y + oy * 2 - 1, 3, 3, C_WHITE);
            rect(fb, x - 1, y - 1, 3, 3, C_BLACK);
            px(fb, x + ox * 2, y + oy * 2, C_BLACK);
            if(!ox || !oy) // square on: a wider head
                px(fb, x + ox + (oy != 0), y + oy + (ox != 0), C_BLACK),
                    px(fb, x + ox - (oy != 0), y + oy - (ox != 0), C_BLACK);
            px(fb, x - ox, y - oy, C_WHITE);
        }
    }
    if(g->idle) { // what idle is up to, top middle
        const char* t = g->rest           ? "REST" :
                        g->goal == G_HUNT ? "HUNT" :
                        g->goal == G_ROAM ? "ROAM" :
                                            "IDLE";
        char b2[12];
        snprintf(b2, sizeof(b2), "%s%.*s", t, (int)(g->tick / 8 % 4), "...");
        fb_text(fb, 64 - (fb_text_w(t, 1) + 12) / 2, 2, b2, 1, true);
    }
    if(g->banner_t) {
        char n[24];
        snprintf(n, sizeof(n), "%s", g->banner);
        upper(n);
        int bw = fb_text_w(n, 1) + 20, bx = (SCR_W - bw) / 2;
        int slide = g->banner_t > 52 ? (g->banner_t - 52) * 2 :
                    g->banner_t < 8  ? (8 - g->banner_t) * 2 :
                                       0;
        int by = 14 - slide;
        panel(fb, bx, by, bw, 11);
        frame(fb, bx + 2, by + 2, bw - 4, 7);
        px(fb, bx + 5, by + 5, C_BLACK), px(fb, bx + bw - 6, by + 5, C_BLACK);
        fb_text(fb, bx + 10, by + 3, n, 1, false);
    }
    if(g->toast_t) {
        int tw2 = fb_text_w(g->toast, 1) + 8, tx = (SCR_W - tw2) / 2;
        panel(fb, tx, 47, tw2, 9);
        fb_text(fb, tx + 4, 49, g->toast, 1, false);
    }
}

// ---------------------------------------------------------------- screens

static void title(uint8_t* fb, const Game* g) {
    memset(fb, 0, FB_SIZE);
    // distant rooftops and a lantern-lit square
    for(int x = 0; x < SCR_W; x++) {
        int h = 44 + (int)(lf_hash(3, x / 9, 0, 1) % 6);
        for(int y = h; y < SCR_H; y++)
            px(fb, x, y, C_BLACK);
    }
    int sway = (int)((g->tick / 8) % 4);
    sway = sway == 3 ? 1 : sway;
    nlights = 0;
    add_light(64, 11, 23 + (int)(lf_hash(1, g->tick / 3, 0, 0) % 3));
    night_pass(fb, 16);
    for(int y = 0; y < 4; y++)
        px(fb, 64, y, C_BLACK);
    blit(fb, &SPR_BIGLANTERN, 56 + sway - 1, 3, 0);
    draw_rain(fb, g);
    static const Spr* const LOGO[] = {
        &SPR_LOGO_D,
        &SPR_LOGO_U,
        &SPR_LOGO_S,
        &SPR_LOGO_K,
        &SPR_LOGO_W,
        &SPR_LOGO_I,
        &SPR_LOGO_C,
        &SPR_LOGO_K};
    rect(fb, 13, 25, 101, 14, C_BLACK); // no glow showing between the letters
    int lx = 13; // the letters are 101 wide with their gaps
    for(int i = 0; i < 8; i++) {
        blit(fb, LOGO[i], lx, 25, B_INVERT);
        lx += LOGO[i]->w;
    }
    int n = game_menu(g, -1, NULL, 0);
    for(int i = 0; i < n; i++) {
        char b[20];
        game_menu(g, i, b, sizeof(b));
        int y = n == 1 ? 48 : 44 + i * 8;
        text_c(fb, 64, y, b, 1, true);
        if(g->cursor == i && (g->tick & 8)) {
            int w = fb_text_w(b, 1);
            fb_text(fb, 64 - w / 2 - 8, y, ">", 1, true);
            fb_text(fb, 64 + w / 2 + 5, y, "<", 1, true);
        }
    }
}

static uint8_t mapc[64 * 64 / 8];
static bool map_ok;

static bool map_seen(const Game* g, int x, int y) {
    int i = (y / 8) * 32 + x / 8;
    return g->explored[i >> 3] >> (i & 7) & 1;
}

// Under ground: the plan of the rooms walked so far.
static void dun_map(uint8_t* fb, const Game* g) {
    rect(fb, 0, 0, SCR_W, SCR_H, C_BLACK);
    for(int y = 0; y < DUN_H; y++)
        for(int x = 0; x < DUN_W; x++) {
            uint8_t t = dun_tile(x, y);
            if(t < D_FLOOR) continue;
            int k = dun_room_at(x, y);
            bool seen = k >= 0 && (g->seen >> k & 1);
            for(int j = 0; j < 9 && k < 0 && !seen;
                j++) { // a passage shows from a room that is known
                int q = dun_room_at(x + (j % 3 - 1) * 3, y + (j / 3 - 1) * 3);
                seen = q >= 0 && (g->seen >> q & 1);
            }
            if(!seen) continue;
            bool mark = t == D_CHEST || t == D_STAIRS || t == D_GATE;
            if(!mark || (g->tick & 4)) px(fb, 8 + x, 14 + y, C_WHITE);
        }
    if(g->tick & 4) rect(fb, 7 + g->pl.x, 13 + g->pl.y, 3, 3, C_XOR);
    rect(fb, 64, 0, 64, 64, C_WHITE);
    frame(fb, 64, 0, 64, 64);
    char b[24];
    text_c(fb, 96, 4, "MAP", 2, false);
    snprintf(b, sizeof(b), "%s", DUN_NAME[g->dun - 1]);
    upper(b);
    text_c(fb, 96, 20, b, 1, false);
    int seen = 0;
    for(int i = 0; i < dun_n; i++)
        seen += g->seen >> i & 1;
    snprintf(b, sizeof(b), "ROOMS %d/%d", seen, dun_n);
    text_c(fb, 96, 32, b, 1, false);
    text_c(fb, 96, 42, g->dkey ? "KEY IN HAND" : "", 1, false);
}

static void map_screen(uint8_t* fb, const Game* g) {
    if(g->dun) {
        dun_map(fb, g);
        return;
    }
    memset(fb, 0, FB_SIZE);
    if(!map_ok) {
        memset(mapc, 0, sizeof(mapc));
        for(int my = 0; my < 64; my++)
            for(int mx = 0; mx < 64; mx++) {
                int ci = (my / 2) * 32 + mx / 2; // 8x8-tile chunks, two map pixels each
                bool seen = g->explored[ci >> 3] >> (ci & 7) & 1;
                bool black;
                if(!seen)
                    black = ((mx + my) & 1) || (my & 1);
                else {
                    uint8_t t = world_base(g->seed, mx * 4 + 2, my * 4 + 2);
                    int reg = region_at(g->seed, mx * 4 + 2, my * 4 + 2);
                    if(t == T_DEEP)
                        black = true;
                    else if(t == T_WATER)
                        black = (mx + my) & 1;
                    else if(t == T_ICE)
                        black = (mx & 3) == 1 && (my & 1);
                    else if(reg == R_SUN)
                        black = !((mx + my * 2) & 3) && (my & 1);
                    else if(reg == R_MIRE)
                        black = t == T_BOG || t == T_REED ? (mx + my) % 3 == 0 : false;
                    else if(t == T_TREE || t == T_PINE || t == T_SPINE || t == T_BUSH)
                        black = !(mx & 1) && !(my & 1);
                    else if(t == T_ROCK)
                        black = (mx & 1) && (my & 1);
                    else
                        black = false;
                }
                if(black) mapc[my * 8 + mx / 8] |= 1 << (mx & 7);
            }
        int x, y;
        for(int i = 0; i < 50; i++) // the roads, where they have been seen
            for(int t = 0; world_road(g->seed, i, t, &x, &y); t += 4)
                if(map_seen(g, x, y)) mapc[y / 4 * 8 + x / 32] |= 1 << (x / 4 & 7);
        map_ok = true;
    }
    for(int my = 0; my < 64; my++)
        memcpy(fb + my * 16, mapc + my * 8, 8);
    for(int cy = 0; cy * CELL < WORLD; cy++)
        for(int cx = 0; cx * CELL < WORLD; cx++) {
            Village v;
            village_in_cell(g->seed, cx, cy, &v);
            if(!v.ok) continue;
            if(!map_seen(g, v.x, v.y)) continue;
            int x = v.x / 4, y = v.y / 4;
            rect(fb, x - 2, y - 2, 5, 5, C_BLACK);
            rect(fb, x - 1, y - 1, 3, 3, C_WHITE);
        }
    for(int d = 0; d < N_DOOR; d++) { // lairs found: a black arch, hollow once cleared
        Door o = world_door(g->seed, d);
        if(!o.ok || !map_seen(g, o.x, o.y)) continue;
        int x = o.x / 4, y = o.y / 4;
        rect(fb, x - 3, y - 3, 7, 6, C_WHITE);
        rect(fb, x - 1, y - 2, 3, 1, C_BLACK), rect(fb, x - 2, y - 1, 5, 3, C_BLACK);
        if(g->relics >> d & 1) rect(fb, x - 1, y - 1, 3, 3, C_WHITE);
    }
    int gx, gy;
    if(game_goal(g, g->track, &gx, &gy) && (g->tick / 8 & 1)) { // where the tale leads
        gx /= 4, gy /= 4;
        rect(fb, gx - 1, gy - 7, 3, 5, C_WHITE);
        rect(fb, gx, gy - 7, 1, 3, C_XOR), rect(fb, gx, gy - 3, 1, 1, C_XOR);
    }
    int hx = g->pl.x / 4, hy = g->pl.y / 4;
    if(g->tick & 4) {
        rect(fb, hx - 2, hy, 5, 1, C_XOR);
        rect(fb, hx, hy - 2, 1, 5, C_XOR);
    }
    rect(fb, 64, 0, 64, 64, C_WHITE);
    frame(fb, 64, 0, 64, 64);
    text_c(fb, 96, 4, "MAP", 2, false);
    char b[24];
    Village v;
    if(village_at(g->seed, g->pl.x, g->pl.y, &v))
        village_name(&v, b, sizeof(b));
    else
        snprintf(b, sizeof(b), "%s", REGION_NAME[g->region]);
    upper(b);
    text_c(fb, 96, 20, b, 1, false);
    snprintf(b, sizeof(b), "DAY %lu", (unsigned long)(g->play_ticks / DAY_LEN + 1));
    text_c(fb, 96, 30, b, 1, false);
    int seen = 0;
    for(int i = 0; i < 128; i++)
        for(int k = 0; k < 8; k++)
            seen += g->explored[i] >> k & 1;
    snprintf(b, sizeof(b), "%d%% SEEN", (seen * 100 + 1023) / 1024);
    text_c(fb, 96, 38, b, 1, false);
    rect(fb, 68, 48, 5, 5, C_BLACK), rect(fb, 69, 49, 3, 3, C_WHITE);
    fb_text(fb, 75, 48, "TOWN", 1, false);
    rect(fb, 98, 50, 5, 1, C_BLACK), rect(fb, 100, 48, 1, 5, C_BLACK);
    fb_text(fb, 105, 48, "YOU", 1, false);
    rect(fb, 69, 56, 3, 1, C_BLACK), rect(fb, 68, 57, 5, 3, C_BLACK);
    fb_text(fb, 75, 56, "LAIR", 1, false);
    rect(fb, 100, 55, 1, 3, C_BLACK), rect(fb, 100, 59, 1, 1, C_BLACK);
    fb_text(fb, 105, 56, "TALE", 1, false);
}

void render(const Game* g, uint8_t* fb) {
    nlights = 0;
    if(g->ui == UI_TITLE) {
        title(fb, g);
        return;
    }
    if(g->ui == UI_MAP) {
        map_screen(fb, g);
        return;
    }
    map_ok = false;
    memset(fb, 0, FB_SIZE);

    int hx, hy;
    game_hero_px(g, &hx, &hy);
    int cx = hx - (SCR_W / 2 - 4), cy = hy - (SCR_H / 2 - 3);
    if(cx < 0) cx = 0;
    if(cy < 0) cy = 0;
    int mw = (g->dun ? DUN_W : WORLD) * TILE - SCR_W, mh = (g->dun ? DUN_H : WORLD) * TILE - SCR_H;
    if(cx > mw) cx = mw;
    if(cy > mh) cy = mh;
    if(g->shake && (g->opt & OPT_SHAKE)) cx += (g->tick & 1) ? 1 : -1, cy += (g->tick & 2) ? 1 : 0;
    int dark = game_darkness(g);

    if(!g->dun) cache_tiles(g, (cx >> 3) - 2, (cy >> 3) - 2);

    int tx0 = cx >> 3, ty0 = cy >> 3;
    for(int ty = ty0; ty <= ty0 + 8; ty++)
        for(int tx = tx0; tx <= tx0 + 16; tx++)
            ground(fb, g, tx, ty, tx * TILE - cx, ty * TILE - cy);

    if(g->dun) draw_tele(fb, g, cx, cy);
    for(int i = 0; i < MAX_FOOT; i++) { // footprints fade out
        const Foot* f = &g->foot[i];
        if(f->age >= 200 || (f->age > 120 && (f->age & 1))) continue;
        if(f->x == 0 && f->y == 0) continue;
        int sx = f->x * TILE - cx, sy = f->y * TILE - cy;
        bool vert = f->face == F_UP || f->face == F_DOWN;
        px(fb, sx + (vert ? 2 : 1), sy + (vert ? 2 : 3), C_BLACK);
        px(fb, sx + (vert ? 5 : 5), sy + (vert ? 5 : 5), C_BLACK);
    }

    // actors in screen space, drawn row by row so props in front cover them
    typedef struct {
        int x, y, row;
        int8_t idx; // -1 hero, -2 pet
    } Act;
    Act act[MAX_ENT + 2];
    int na = 0;
    act[na++] = (Act){hx - cx, hy - cy, (hy + 7) >> 3, -1};
    if(g->pet && (g->pt.x != g->pl.x || g->pt.y != g->pl.y || g->pt.mv)) {
        int ex, ey;
        ent_px(&g->pt, &ex, &ey);
        act[na++] = (Act){ex - cx, ey - cy, (ey + 7) >> 3, -2};
    }
    for(int i = 0; i < MAX_ENT; i++) {
        const Ent* e = &g->ents[i];
        if(!e->type) continue;
        int ex, ey;
        ent_px(e, &ex, &ey);
        if(ex - cx < -16 || ex - cx > SCR_W + 8 || ey - cy < -16 || ey - cy > SCR_H + 16) continue;
        act[na++] = (Act){ex - cx, ey - cy, (ey + (ent_big(e) ? 15 : 7)) >> 3, (int8_t)i};
    }
    for(int ty = ty0 - 1; ty <= ty0 + 10; ty++) {
        for(int tx = tx0 - 2; tx <= tx0 + 16; tx++)
            prop(fb, g, tx, ty, tx * TILE - cx, ty * TILE - cy, dark);
        for(int a = 0; a < na; a++) {
            if(act[a].row != ty) continue;
            int sx = act[a].x, sy = act[a].y;
            if(act[a].idx == -2)
                draw_pet(fb, g, &g->pt, g->pet, sx, sy);
            else if(act[a].idx < 0) {
                draw_hero(fb, g, sx, sy);
                draw_slash(fb, g, sx, sy);
            } else
                draw_ent(fb, g, &g->ents[act[a].idx], act[a].idx, sx, sy);
            // wading through tall grass
            int wx = (sx + cx + 4) >> 3, wy = (sy + cy + 4) >> 3;
            const Ent* e = act[a].idx == -2 ? &g->pt :
                           act[a].idx < 0   ? &g->pl :
                                              &g->ents[act[a].idx];
            uint8_t under = tile(g, wx, wy);
            if((under == T_TALL || under == T_REED) && e->type != E_SHADE && !ent_big(e))
                blit(fb, &SPR_TALLFRONT, wx * TILE - cx, wy * TILE - cy + 4, B_INK);
        }
    }

    draw_fishing(fb, g, cx, cy, hx - cx, hy - cy);
    draw_shots(fb, g, cx, cy);
    draw_parts(fb, g, cx, cy, dark);

    if(dark) {
        int r = game_lamp(g) + (int)(lf_hash(9, g->tick / 4, 0, 0) % 2);
        add_light(hx - cx + 4, hy - cy + 3, r);
        night_pass(fb, dark);
        if(dark >= 12 && !g->dun) // fireflies over the long grass
            for(int ty = ty0; ty <= ty0 + 8; ty++)
                for(int tx = tx0; tx <= tx0 + 16; tx++) {
                    if(tile(g, tx, ty) != T_TALL) continue;
                    uint32_t h = lf_hash(g->seed, tx, ty, 21);
                    if(h % 5) continue;
                    int ph = (int)((g->tick + h) % 64);
                    if(ph > 40) continue;
                    int fx = tx * TILE - cx + (int)(h >> 8) % 8 + (ph / 8) % 3 - 1,
                        fy = ty * TILE - cy + (int)(h >> 12) % 6 - ph / 16;
                    px(fb, fx, fy, C_WHITE);
                }
    }
    if(!g->dun && (g->opt & OPT_RAIN)) {
        if(g->region == R_FROST)
            draw_snow(fb, g);
        else if(g->region == R_SUN)
            draw_sand(fb, g);
        else if(g->rain)
            draw_rain(fb, g);
        else if(g->region == R_MIRE && dark < 8)
            draw_mist(fb, g, cx, cy);
    }
    if((g->bolt == 3 || g->bolt == 1) && (g->opt & OPT_FLASH))
        for(int i = 0; i < FB_SIZE; i++)
            fb[i] ^= 0xff;

    hud(fb, g);

    if(g->ui == UI_DEAD) {
        for(int i = 0; i < FB_SIZE; i++)
            fb[i] |= ((i >> 4) & 1) ? 0x55 : 0xaa;
        panel(fb, 14, 14, 100, 36);
        frame(fb, 16, 16, 96, 32);
        text_c(fb, 64, 20, "YOU FELL", 2, false);
        text_c(fb, 64, 33, g->dlg_text, 1, false);
        text_c(fb, 64, 41, "OK: WAKE BY THE WELL", 1, false);
    }
}
