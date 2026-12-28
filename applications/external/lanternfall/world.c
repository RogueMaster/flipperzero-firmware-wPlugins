// Duskwick for Flipper Zero: the island and the dungeons. Everything here is a pure function of the
// seed, apart from the dungeon map in use, which chests and gates change.
#include "game.h"
#include <stdio.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
static int iabs(int v) {
    return v < 0 ? -v : v;
}

static const char* const PRE[] = {"Willow",   "Lantern", "Mist",   "Amber",   "Cedar",   "Heron",
                                  "Moss",     "Rain",    "Pine",   "Ember",   "Plum",    "Stone",
                                  "Reed",     "Dusk",    "Fern",   "Sorrel",  "Thistle", "Hazel",
                                  "Kettle",   "Lark",    "Alder",  "Bramble", "Copper",  "Elder",
                                  "Foxglove", "Gorse",   "Hollin", "Ivy",     "Juniper", "Linden"};
static const char* const SUF[] = {"mere",  "ford",  "by",    "wick",   "hollow", "stead", "cross",
                                  "brook", "fall",  "haven", "gate",   "dale",   "combe", "well",
                                  "field", "hythe", "leigh", "thorpe", "worth",  "bury"};

// Village layout, centred on the well at (11, 9). Houses are 2x2 ('H'/'T' anchor, 'h' the rest).
static const char* const TPL[VIL_H] = {
    "...........=...........", "..Hh.......=.......Th..", "..hh..L....=....L..hh..",
    ".FFFF......=......FFFF.", ".ffff..Th..=..Hh..cccc.", ".cccc..hh..=..hh..ffff.",
    ".ffff......=......cccc.", ".FFFF..L.#####.L..FFFF.", "........##B#S##........",
    "==========#W#==========", "........#K#####........", ".FFFF..L.#####.L.......",
    ".ffff......=......Hh...", ".cccc..Hh..=......hh...", ".ffff..hh..=..Th.......",
    ".FFFF......=..hh..L....", "..L..Th....=...........", ".....hh....=....Hh.....",
    "...........=....hh.....",
};

// ---------------------------------------------------------------- world

uint32_t lf_hash(uint32_t seed, int32_t x, int32_t y, uint32_t salt) {
    uint32_t h = seed ^ (salt * 0x9E3779B9u);
    h ^= (uint32_t)x * 0x85EBCA6Bu;
    h = (h ^ (h >> 13)) * 0xC2B2AE35u;
    h ^= (uint32_t)y * 0x27D4EB2Fu;
    h = (h ^ (h >> 15)) * 0x165667B1u;
    return h ^ (h >> 16);
}

static int vnoise(uint32_t seed, int x, int y, int s, uint32_t salt) {
    int gx = x / s, gy = y / s;
    int fx = (x % s) * 256 / s, fy = (y % s) * 256 / s;
    fx = fx * fx * (768 - 2 * fx) >> 16; // smoothstep in 0..256
    fy = fy * fy * (768 - 2 * fy) >> 16;
    int a = lf_hash(seed, gx, gy, salt) & 255, b = lf_hash(seed, gx + 1, gy, salt) & 255;
    int c = lf_hash(seed, gx, gy + 1, salt) & 255, d = lf_hash(seed, gx + 1, gy + 1, salt) & 255;
    int top = a + (b - a) * fx / 256, bot = c + (d - c) * fx / 256;
    return top + (bot - top) * fy / 256;
}

static int height_at(uint32_t seed, int x, int y) {
    int h = (vnoise(seed, x, y, 32, 1) * 5 + vnoise(seed, x, y, 12, 2) * 3 +
             vnoise(seed, x, y, 5, 3) * 2) /
            10;
    int e = x < y ? x : y;
    if(WORLD - 1 - x < e) e = WORLD - 1 - x;
    if(WORLD - 1 - y < e) e = WORLD - 1 - y;
    if(e < 30) h -= (30 - e) * 5; // ocean all round
    int ax = x - WORLD / 2, ay = y - WORLD / 2;
    if(ax < 0) ax = -ax;
    if(ay < 0) ay = -ay;
    int d = ax > ay ? ax : ay;
    if(d < 26) h += (26 - d) * 3; // dry land round the first village
    return h;
}

const char* const REGION_NAME[R_COUNT] =
    {"The Vale", "Elderwood", "Mirefen", "Frostfell", "Sunscar"};

// The Vale round the first village, then a region each way: snow and desert face each other across the
// island, as do the old forest and the marsh. Which side each is on depends on the seed.
int region_at(uint32_t seed, int x, int y) {
    int dx = x - WORLD / 2, dy = y - WORLD / 2, wob = vnoise(seed, x, y, 24, 41) / 6 - 21;
    int ax = iabs(dx), ay = iabs(dy);
    if((ax > ay ? ax + ay / 2 : ay + ax / 2) + wob < 56) return R_VALE;
    uint32_t h = lf_hash(seed, 0, 0, 42);
    if(ax + wob > ay) return ((dx > 0) ^ (h & 1)) ? R_ELDER : R_MIRE;
    return ((dy > 0) ^ ((h >> 1) & 1)) ? R_SUN : R_FROST;
}

uint8_t world_base(uint32_t seed, int x, int y) {
    if(x < 0 || y < 0 || x >= WORLD || y >= WORLD) return T_DEEP;
    int h = height_at(seed, x, y);
    if(h < 88) return T_DEEP;
    int reg = region_at(seed, x, y);
    if(h < 103) return reg == R_FROST ? T_ICE : T_WATER;
    int r = lf_hash(seed, x, y, 9) & 1023;
    int m = h < 112 && reg == R_VALE ? 0 : vnoise(seed, x, y, 20, 4);
    switch(reg) {
    case R_ELDER: // great old trees, and glades between them
        if(h < 110) return r < 14 ? T_ROCK : T_SAND;
        if(m < 92) return r < 60 ? T_FLOWER : r < 120 ? T_TALL : r < 150 ? T_MUSH : T_GRASS;
        if(r < 290) return (r & 3) ? T_TREE : T_PINE;
        return r < 330 ? T_BUSH : r < 370 ? T_MUSH : r < 440 ? T_TALL : T_GRASS;
    case R_MIRE: { // pools you can wade, reeds and drowned trees
        int p = vnoise(seed, x, y, 6, 5);
        if(p > 158) return r < 160 ? T_REED : T_BOG;
        if(h < 108 || p > 140) return r < 420 ? T_REED : r < 450 ? T_DEAD : T_GRASS;
        return r < 60  ? T_DEAD :
               r < 90  ? T_BUSH :
               r < 115 ? T_MUSH :
               r < 135 ? T_ROCK :
               r < 230 ? T_TALL :
                         T_GRASS;
    }
    case R_FROST:
        if(h > 192 && r < 260) return T_ROCK;
        if(m > 145) return r < 270 ? T_SPINE : r < 290 ? T_ROCK : T_SNOW;
        return r < 24 ? T_ROCK : r < 58 ? T_SPINE : T_SNOW;
    case R_SUN: // dunes, green only at the water's edge
        if(h < 109) return r < 60 ? T_TREE : r < 260 ? T_TALL : r < 330 ? T_FLOWER : T_GRASS;
        if(h > 192 && r < 260) return T_ROCK;
        return r < 34 ? T_CACTUS : r < 56 ? T_ROCK : r < 64 ? T_DEAD : T_DUNE;
    }
    if(h < 112) return r < 14 ? T_ROCK : T_SAND;
    if(h > 196) return r < 300 ? T_ROCK : r < 420 ? T_TALL : T_GRASS;
    if(m > 150) { // woods
        if(r < 430) return h > 165 ? T_PINE : T_TREE;
        if(r < 500) return T_BUSH;
        if(r < 530) return T_TALL;
        return T_GRASS;
    }
    if(m < 80) { // dry heath
        if(r < 30) return T_ROCK;
        if(r < 80) return T_FLOWER;
        if(r < 150) return T_TALL;
        return T_GRASS;
    }
    if(vnoise(seed, x, y, 6, 5) > 182) return r < 40 ? T_FLOWER : T_TALL;
    if(r < 22) return T_TREE;
    if(r < 40) return T_BUSH;
    if(r < 75) return T_FLOWER;
    return T_GRASS;
}

static uint8_t region_ground(int reg) {
    return reg == R_FROST ? T_SNOW : reg == R_SUN ? T_DUNE : T_GRASS;
}

int world_level(uint32_t seed, int x, int y) {
    static const uint8_t more[R_COUNT] = {0, 0, 1, 2, 3};
    int ax = iabs(x - WORLD / 2), ay = iabs(y - WORLD / 2);
    return 1 + (ax > ay ? ax : ay) / 22 + more[region_at(seed, x, y)];
}

static bool base_land(
    uint32_t seed,
    int x,
    int y) { // dry, whatever the region: villages were placed by this in 1.0 and must not move
    return x >= 0 && y >= 0 && x < WORLD && y < WORLD && height_at(seed, x, y) >= 103;
}

static void village_compute(uint32_t seed, int cx, int cy, Village* v);

// Villages are looked up for every tile drawn and every step taken, so keep the last few cells.
void village_in_cell(uint32_t seed, int cx, int cy, Village* v) {
    static struct {
        uint32_t seed;
        int16_t cx, cy;
        bool used;
        Village v;
    } cache[6];
    static uint8_t next;
    for(int i = 0; i < 6; i++)
        if(cache[i].used && cache[i].seed == seed && cache[i].cx == cx && cache[i].cy == cy) {
            *v = cache[i].v;
            return;
        }
    village_compute(seed, cx, cy, v);
    cache[next].seed = seed, cache[next].cx = cx, cache[next].cy = cy, cache[next].used = true;
    cache[next].v = *v;
    next = (next + 1) % 6;
}

static void village_compute(uint32_t seed, int cx, int cy, Village* v) {
    memset(v, 0, sizeof(*v));
    if(cx < 0 || cy < 0 || cx * CELL >= WORLD || cy * CELL >= WORLD) return;
    uint32_t h = lf_hash(seed, cx, cy, 77);
    v->h = h;
    v->id = (uint16_t)(cy * 8 + cx + 1);
    if(cx == WORLD / 2 / CELL &&
       cy == WORLD / 2 / CELL) { // the first village, where every journey starts
        v->ok = true;
        v->x = WORLD / 2, v->y = WORLD / 2;
        return;
    }
    if(h % 100 >= 80) return;
    // a few tries to find dry ground for the whole layout
    static const int8_t probe[9][2] = {
        {0, 0}, {-11, -9}, {11, -9}, {-11, 9}, {11, 9}, {0, -9}, {0, 9}, {-11, 0}, {11, 0}};
    for(int k = 0; k < 5; k++, h = lf_hash(seed, cx, cy, 78 + k)) {
        v->x = cx * CELL + 12 + (h >> 8) % 25;
        v->y = cy * CELL + 10 + (h >> 16) % 29;
        v->mirror = (h >> 24) & 3;
        bool dry = true;
        for(int i = 0; i < 9 && dry; i++)
            dry = base_land(seed, v->x + probe[i][0], v->y + probe[i][1]);
        if(dry) {
            v->ok = true;
            return;
        }
    }
}

bool village_at(uint32_t seed, int x, int y, Village* v) {
    if(x < 0 || y < 0 || x >= WORLD || y >= WORLD) return false;
    Village tmp;
    if(!v) v = &tmp;
    village_in_cell(seed, x / CELL, y / CELL, v);
    if(!v->ok) return false;
    int dx = x - v->x, dy = y - v->y;
    return dx >= -VIL_W / 2 && dx <= VIL_W / 2 && dy >= -VIL_H / 2 && dy <= VIL_H / 2;
}

void village_name(const Village* v, char* out, int n) {
    if(v->x == WORLD / 2 && v->y == WORLD / 2) {
        snprintf(out, n, "Duskwick");
        return;
    }
    snprintf(out, n, "%s%s", PRE[v->h % COUNT(PRE)], SUF[(v->h >> 5) % COUNT(SUF)]);
}

static char village_char(const Village* v, int x, int y) {
    int lx = x - v->x + VIL_W / 2, ly = y - v->y + VIL_H / 2;
    if(v->mirror & 1) lx = VIL_W - 1 - lx;
    if(v->mirror & 2) ly = VIL_H - 1 - ly;
    return TPL[ly][lx];
}

// ---------------------------------------------------------------- roads and doors

// Every 48-tile cell has a node: its village, or a crossroads where there is none but there is land. Nodes
// are joined to their neighbours by winding roads, with bridges over water, so all of the island can be
// walked. Worked out once a seed; after that a tile only looks at the four links around it.
#define NC 5
typedef struct {
    int16_t x, y;
    bool ok, vil;
} Node;
static struct {
    uint32_t seed;
    bool ready;
    Node n[NC][NC];
    bool h[NC][NC], v[NC][NC]; // a road to the node right, below
    Door door[N_DOOR];
} W;

// The span of link i (dir 0 right, 1 down) along its axis: t runs a0..a1, and side(t) is the other axis.
typedef struct {
    int a0, a1, b0, b1, id;
} Link;
static bool link_of(int cx, int cy, int dir, Link* l) {
    if(cx < 0 || cy < 0 || cx + !dir >= NC || cy + dir >= NC) return false;
    const Node *p = &W.n[cy][cx], *q = &W.n[cy + dir][cx + !dir];
    if(!p->ok || !q->ok) return false;
    if(dir)
        *l = (Link){p->y + (p->vil ? 10 : 0), q->y - (q->vil ? 10 : 0), p->x, q->x, 0};
    else
        *l = (Link){p->x + (p->vil ? 12 : 0), q->x - (q->vil ? 12 : 0), p->y, q->y, 0};
    l->id = (cy * NC + cx) * 2 + dir;
    return true;
}
static int link_side(const Link* l, int t) { // t from 0 at a0 to n at a1 + 1
    int n = l->a1 - l->a0 + 1, e = t < n - t ? t : n - t;
    if(e > 8) e = 8;
    int s = l->b0 + (l->b1 - l->b0) * t / n;
    return e > 0 ? s + (vnoise(W.seed, t, l->id * 9, 9, 60) - 128) * e / 150 : s;
}
static bool link_covers(const Link* l, int a, int b) {
    if(a < l->a0 || a > l->a1) return false;
    int lo = l->b0 < l->b1 ? l->b0 : l->b1, hi = l->b0 < l->b1 ? l->b1 : l->b0;
    if(b < lo - 8 || b > hi + 8) return false;
    int p = link_side(l, a - l->a0), q = link_side(l, a - l->a0 + 1);
    return b >= (p < q ? p : q) && b <= (p < q ? q : p);
}

static int root(uint8_t* up, int i) {
    while(up[i] != i)
        i = up[i];
    return i;
}

static void doors_init(void);

static void world_init(uint32_t seed) {
    if(W.ready && W.seed == seed) return;
    memset(&W, 0, sizeof(W));
    W.seed = seed;
    for(int cy = 0; cy < NC; cy++)
        for(int cx = 0; cx < NC; cx++) {
            Node* n = &W.n[cy][cx];
            Village v;
            village_in_cell(seed, cx, cy, &v);
            if(v.ok) {
                *n = (Node){v.x, v.y, true, true};
                continue;
            }
            for(int k = 0; k < 6 && !n->ok; k++) {
                uint32_t h = lf_hash(seed, cx, cy, 90 + k);
                int x = cx * CELL + 12 + (h >> 8) % 25, y = cy * CELL + 10 + (h >> 16) % 29;
                if(base_land(seed, x, y)) *n = (Node){x, y, true, false};
            }
        }
    // Roads that need little bridging, then whatever it takes to join up the rest
    uint8_t up[NC * NC], water[NC * NC * 2];
    for(int i = 0; i < NC * NC; i++)
        up[i] = i;
    for(int i = 0; i < NC * NC * 2; i++) {
        Link l;
        water[i] = 255;
        if(!link_of(i / 2 % NC, i / 2 / NC, i & 1, &l)) continue;
        int wet = 0;
        for(int t = l.a0; t <= l.a1; t++) {
            int s = link_side(&l, t - l.a0);
            wet += (i & 1) ? !base_land(seed, s, t) : !base_land(seed, t, s);
        }
        water[i] = wet;
    }
    for(int w = 0; w < 100; w++)
        for(int i = 0; i < NC * NC * 2; i++) {
            if(water[i] != w) continue;
            int a = i / 2, b = a + ((i & 1) ? NC : 1), ra = root(up, a), rb = root(up, b);
            if(ra == rb && w > 7) continue;
            up[ra] = rb;
            if(i & 1)
                W.v[a / NC][a % NC] = true;
            else
                W.h[a / NC][a % NC] = true;
        }
    doors_init();
    W.ready = true;
}

// Each door stands a few steps above an east-west road, joined to it by a path of its own.
static void doors_init(void) {
    uint32_t taken[2] = {0, 0}; // a bit for each half of each road
    for(int d = 0; d < N_DOOR; d++) {
        int best = -1, bx = 0, by = 0;
        uint32_t bs = 0xffffffff;
        for(int i = 0; i < NC * NC * 2; i++) {
            int cy = i / 2 / NC, cx = i / 2 % NC, slot = i & 1;
            Link l;
            if((taken[i >> 5] >> (i & 31) & 1) || !W.h[cy][cx] || !link_of(cx, cy, 0, &l))
                continue;
            int n = l.a1 - l.a0 + 1;
            if(n < 9) continue;
            int x = l.a0 + (n < 18 ? n / 2 : n * (slot + 1) / 3);
            if(n < 18 && slot) continue;
            int y = 999;
            for(int k = -2; k <= 3; k++) {
                int s = link_side(&l, x + k - l.a0);
                if(s < y) y = s;
            }
            y -= 3;
            int far = iabs(x - WORLD / 2) + iabs(y - WORLD / 2), reg = region_at(W.seed, x, y);
            // the right region first; the Deep as far out as it goes, the Vale's lair close to home
            uint32_t s = d == DEEP ?
                             (uint32_t)(1000 - far) :
                             (reg == d ? 0 :
                              reg      ? 4000 :
                                         8000) +
                                 (d == R_VALE ? (uint32_t)far : lf_hash(W.seed, i, d, 91) % 1000);
            if(s < bs) bs = s, best = i, bx = x, by = y;
        }
        if(best < 0) continue;
        taken[best >> 5] |= 1u << (best & 31);
        W.door[d] = (Door){bx, by, true};
    }
}

Door world_door(uint32_t seed, int i) {
    world_init(seed);
    return W.door[i];
}

bool world_sound(uint32_t seed) {
    world_init(seed);
    for(int i = 0; i < N_DOOR; i++)
        if(!W.door[i].ok) return false;
    for(int i = 0; i < R_COUNT; i++)
        if(region_at(seed, W.door[i].x, W.door[i].y) != i) return false;
    return world_villages(seed) >= 8;
}

bool world_road(uint32_t seed, int i, int t, int* x, int* y) {
    world_init(seed);
    int cx = i / 2 % NC, cy = i / 2 / NC;
    Link l;
    if(!((i & 1) ? W.v[cy][cx] : W.h[cy][cx]) || !link_of(cx, cy, i & 1, &l) || t > l.a1 - l.a0)
        return false;
    int s = link_side(&l, t);
    *x = (i & 1) ? s : l.a0 + t, *y = (i & 1) ? l.a0 + t : s;
    return true;
}

static bool on_road(int x, int y) {
    int cx = x / CELL, cy = y / CELL;
    if(cx >= NC || cy >= NC) return false;
    Link l;
    if(W.h[cy][cx] && link_of(cx, cy, 0, &l) && link_covers(&l, x, y)) return true;
    if(cx && W.h[cy][cx - 1] && link_of(cx - 1, cy, 0, &l) && link_covers(&l, x, y)) return true;
    if(W.v[cy][cx] && link_of(cx, cy, 1, &l) && link_covers(&l, y, x)) return true;
    return cy && W.v[cy - 1][cx] && link_of(cx, cy - 1, 1, &l) && link_covers(&l, y, x);
}

uint8_t world_tile(uint32_t seed, int x, int y) {
    if(x < 0 || y < 0 || x >= WORLD || y >= WORLD) return T_DEEP;
    world_init(seed);
    Village v;
    if(village_at(seed, x, y, &v)) switch(village_char(&v, x, y)) {
        case '=':
            return T_PATH;
        case '#':
            return T_PLAZA;
        case 'H':
        case 'T':
        case 'h':
            return T_HOUSE;
        case 'L':
            return T_LANTERN;
        case 'W':
            return T_WELL;
        case 'S':
            return T_STALL;
        case 'B':
            return T_BOARD;
        case 'K':
            return T_BENCH;
        case 'F':
            return T_FENCE;
        case 'f':
            return T_FARM;
        case 'c':
            return T_CROP;
        default: {
            uint8_t t = world_base(seed, x, y);
            return (t == T_TALL || t == T_FLOWER) ? t : region_ground(region_at(seed, x, y));
        }
        }
    bool clear = false;
    for(int i = 0; i < N_DOOR; i++) {
        const Door* d = &W.door[i];
        int dx = x - d->x, dy = y - d->y;
        if(!d->ok || dx < -2 || dx > 2 || dy < -1 || dy > 5) continue;
        if(dy == 0 && dx == 0) return T_DOOR;
        if((dy == 0 && (dx == -1 || dx == 1)) || (dy == -1 && dx >= -1 && dx <= 1)) return T_RUIN;
        if(dx == 0 && dy > 0 && !on_road(x, y)) {
            // the path down to the road: stop once the road has been met
            bool met = false;
            for(int k = 1; k < dy && !met; k++)
                met = on_road(x, d->y + k);
            if(!met) return T_ROAD;
        }
        clear |= dy <= 2;
    }
    if(on_road(x, y)) return base_land(seed, x, y) ? T_ROAD : T_BRIDGE;
    if(clear) return region_ground(region_at(seed, x, y));
    return world_base(seed, x, y);
}

// The nearest village to (x, y) that is not one of the two excluded.
static bool near_village(uint32_t seed, int x, int y, int not1, int not2, Village* out) {
    world_init(seed);
    int bd = 9999, bc = 0;
    for(int c = 0; c < NC * NC; c++) {
        const Node* n = &W.n[c / NC][c % NC];
        int d = iabs(n->x - x) + iabs(n->y - y),
            id = c / NC * 8 + c % NC + 1; // as village_compute()
        if(n->vil && id != not1 && id != not2 && d < bd) bd = d, bc = c;
    }
    if(bd < 9999) village_in_cell(seed, bc % NC, bc / NC, out);
    return bd < 9999;
}

bool tale_village(uint32_t seed, int npc, Village* v) {
    static struct {
        uint32_t seed;
        uint8_t have; // bit = npc
        Village v[N_COUNT];
    } cache;
    if(cache.seed != seed) cache.seed = seed, cache.have = 0;
    if(!(cache.have >> npc & 1)) {
        Village home, *o = &cache.v[npc];
        near_village(seed, WORLD / 2, WORLD / 2, 0, 0, &home);
        *o = home;
        if(npc >= N_ISOLDE && npc <= N_YARA) {
            Door d = world_door(seed, npc - N_ISOLDE + R_ELDER);
            if(d.ok) near_village(seed, d.x, d.y, home.id, 0, o);
        } else if(npc == N_TOBIN)
            near_village(seed, WORLD / 2, WORLD / 2, home.id, 0, o);
        else if(npc == N_VERITY) {
            Village t;
            tale_village(seed, N_TOBIN, &t);
            // well across the island from Tobin, so the letter is a journey
            near_village(seed, WORLD - t.x, WORLD - t.y, home.id, t.id, o);
        }
        cache.have |= 1 << npc;
    }
    *v = cache.v[npc];
    return v->ok;
}

int world_villages(uint32_t seed) {
    int n = 0;
    for(int cy = 0; cy * CELL < WORLD; cy++)
        for(int cx = 0; cx * CELL < WORLD; cx++) {
            Village v;
            village_in_cell(seed, cx, cy, &v);
            n += v.ok;
        }
    return n;
}

bool tile_blocks(uint8_t t) {
    switch(t) {
    case T_SAND:
    case T_GRASS:
    case T_TALL:
    case T_FLOWER:
    case T_PATH:
    case T_PLAZA:
    case T_FARM:
    case T_CROP:
    case T_SNOW:
    case T_ICE:
    case T_DUNE:
    case T_BOG:
    case T_REED:
    case T_MUSH:
    case T_ROAD:
    case T_BRIDGE:
    case D_FLOOR:
    case D_BONES:
    case D_SPIKE:
        return false;
    default:
        return true;
    }
}

bool house_anchor(uint32_t seed, int x, int y) {
    return world_tile(seed, x, y) == T_HOUSE && world_tile(seed, x - 1, y) != T_HOUSE &&
           world_tile(seed, x, y - 1) != T_HOUSE;
}

// ---------------------------------------------------------------- dungeons

static uint8_t dmap[DUN_H][DUN_W];
Room dun_room[N_ROOM];
uint8_t dun_n, dun_boss;

uint8_t dun_tile(int x, int y) {
    return x < 0 || y < 0 || x >= DUN_W || y >= DUN_H ? D_VOID : dmap[y][x];
}
void dun_set(int x, int y, uint8_t t) {
    if(x >= 0 && y >= 0 && x < DUN_W && y < DUN_H) dmap[y][x] = t;
}
int dun_room_at(int x, int y) {
    for(int i = 0; i < dun_n; i++) {
        const Room* r = &dun_room[i];
        if(x >= r->x0 && y >= r->y0 && x < r->x0 + r->w && y < r->y0 + r->h) return i;
    }
    return -1;
}

static void carve(int x0, int y0, int x1, int y1) {
    int dx = x1 > x0 ? 1 : x1 < x0 ? -1 : 0, dy = y1 > y0 ? 1 : y1 < y0 ? -1 : 0;
    for(;; x0 += dx, y0 += dy) {
        if(dmap[y0][x0] == D_VOID) dmap[y0][x0] = D_FLOOR;
        if(x0 == x1 && y0 == y1) return;
    }
}

// Rooms sit in a 4x3 grid of 12x12 cells and grow outwards from the entrance as a tree, so there is always
// a way through; the boss takes the deepest dead end, behind a gate, and the key lies in another one.
void dun_build(uint32_t seed, int d) {
    uint32_t s = lf_hash(seed, d, 0, 200) | 1;
#define R(n) ((int)((s ^= s << 13, s ^= s >> 17, s ^= s << 5) % (uint32_t)(n)))
    memset(dmap, D_VOID, sizeof(dmap));
    int8_t cell[N_ROOM], at[N_ROOM]; // cell -> room, room -> cell
    memset(cell, -1, sizeof(cell));
    uint8_t kids[N_ROOM] = {0};
    int want = d == R_VALE ? 8 : d == DEEP ? 12 : 10, n = 1, c0 = R(N_ROOM);
    cell[c0] = 0, at[0] = c0, dun_room[0] = (Room){.parent = -1};
    while(n < want) {
        int p = R(n), dir = R(4), cx = at[p] % 4 + (dir == 0) - (dir == 1),
            cy = at[p] / 4 + (dir == 2) - (dir == 3), c = cy * 4 + cx;
        if(cx < 0 || cy < 0 || cx > 3 || cy > 2 || cell[c] >= 0) continue;
        cell[c] = n, at[n] = c;
        dun_room[n] = (Room){.parent = p, .depth = dun_room[p].depth + 1};
        kids[p]++, n++;
    }
    dun_n = n, dun_boss = 1;
    for(int i = 1; i < n; i++)
        if(!kids[i] && dun_room[i].depth > (kids[dun_boss] ? 0 : dun_room[dun_boss].depth))
            dun_boss = i;
    for(int i = 0; i < n; i++) {
        Room* r = &dun_room[i];
        r->w = i == dun_boss ? 9 : 5 + R(5), r->h = i == dun_boss ? 9 : 5 + R(4);
        r->x0 = at[i] % 4 * 12 + 1 + R(11 - r->w), r->y0 = at[i] / 4 * 12 + 2 + R(10 - r->h);
        if(i == dun_boss)
            r->x0 = at[i] % 4 * 12 + 2; // clear of the lines corridors run on, or they
        // would open into its side and the gate could be walked round
        for(int y = r->y0; y < r->y0 + r->h; y++)
            for(int x = r->x0; x < r->x0 + r->w; x++)
                dmap[y][x] = R(26) ? D_FLOOR : D_BONES;
    }
#define CX(r) ((r)->x0 + (r)->w / 2)
#define CY(r) ((r)->y0 + (r)->h / 2)
    for(int i = 1; i < n; i++) { // corridors bend on the line between the two cells
        const Room *a = &dun_room[(int)dun_room[i].parent], *b = &dun_room[i];
        int ca = at[(int)b->parent], cb = at[i];
        if(ca / 4 == cb / 4) {
            int mx = (ca > cb ? ca : cb) % 4 * 12;
            carve(CX(a), CY(a), mx, CY(a));
            carve(mx, CY(a), mx, CY(b));
            carve(mx, CY(b), CX(b), CY(b));
            if(i == dun_boss) dmap[CY(b)][cb > ca ? b->x0 - 1 : b->x0 + b->w] = D_GATE;
        } else {
            int my = (ca > cb ? ca : cb) / 4 * 12;
            carve(CX(a), CY(a), CX(a), my);
            carve(CX(a), my, CX(b), my);
            carve(CX(b), my, CX(b), CY(b));
            if(i == dun_boss) dmap[cb > ca ? b->y0 - 1 : b->y0 + b->h][CX(b)] = D_GATE;
        }
    }
    // chests in the dead ends (the first holds the key), pillars and spikes in the big rooms
    int chests = 0;
    for(int pass = 0; pass < 2; pass++)
        for(int i = 1; i < n && chests < 4; i++) {
            const Room* r = &dun_room[i];
            if(i == dun_boss || !!kids[i] != pass || dmap[CY(r)][CX(r)] == D_CHEST) continue;
            if(pass && chests >= 2) break;
            dmap[CY(r)][CX(r)] = D_CHEST, chests++;
        }
    for(int i = 1; i < n; i++) {
        const Room* r = &dun_room[i];
        if(r->w >= 7 && r->h >= 6 && (i == dun_boss || R(2)))
            for(int k = 0; k < 4; k++)
                dmap[(k & 1) ? r->y0 + r->h - 2 : r->y0 + 1]
                    [(k & 2) ? r->x0 + r->w - 2 : r->x0 + 1] = D_PILLAR;
        else if(i != dun_boss && R(3) == 0) {
            int y = r->y0 + 1 + R(r->h - 2); // a row of spikes to time your way over
            for(int x = r->x0; x < r->x0 + r->w; x++)
                if(dmap[y][x] == D_FLOOR || dmap[y][x] == D_BONES) dmap[y][x] = D_SPIKE;
        }
    }
    dmap[dun_room[0].y0 - 1][dun_room[0].x0 + dun_room[0].w - 1] =
        D_STAIRS; // clear of any corridor
    for(int y = 0; y < DUN_H; y++) // walls round everything that can be walked on
        for(int x = 0; x < DUN_W; x++) {
            if(dmap[y][x] != D_VOID) continue;
            bool edge = false;
            for(int k = 0; k < 9 && !edge; k++) {
                uint8_t t = dun_tile(x + k % 3 - 1, y + k / 3 - 1);
                edge = t >= D_FLOOR;
            }
            if(edge) dmap[y][x] = dun_tile(x, y + 1) >= D_FLOOR && R(5) == 0 ? D_TORCH : D_WALL;
        }
#undef R
#undef CX
#undef CY
}
