// The picture: a small painter's-order polygon renderer with dithered faces and drawn edges, and the cockpit.
#include "view.h"
#include "font.h"
#include "models.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define VH       51 // rows of window; the panel is below
#define FOCAL    72.0f
#define NEAR     3.0f
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

int view_faces, view_queued;

static uint8_t* fb;
static int clip_h; // rows the current drawing may touch
static bool paper;
static float mid_x, mid_y;
static V3 cam_pos;
static Basis cam;

// the light, and the world the station hangs over
static V3 SUN, WORLD;
static float sun_r, world_r;
static uint8_t world_type;
static bool world_ring;

// ---------------------------------------------------------------- dots, spans and lines

// Rows of a 4x4 ordered dither, one byte a row, for 0 (none) to 16 (all) dots lit
static uint8_t dither[17][4];

static void dither_make(void) {
    static const uint8_t B[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for(int l = 0; l <= 16; l++)
        for(int y = 0; y < 4; y++) {
            uint8_t v = 0;
            for(int x = 0; x < 8; x++)
                v |= (B[y][x & 3] < l) << x;
            dither[l][y] = v;
        }
}

static inline void px(int x, int y, bool on) {
    if((unsigned)x >= SCR_W || (unsigned)y >= (unsigned)clip_h) return;
    uint8_t *p = fb + y * 16 + (x >> 3), m = 1 << (x & 7);
    *p = on ? *p | m : *p & ~m;
}
static inline void px_xor(int x, int y) {
    if((unsigned)x < SCR_W && (unsigned)y < (unsigned)clip_h)
        fb[y * 16 + (x >> 3)] ^= 1 << (x & 7);
}

static void span(int y, int x0, int x1, int level) { // both ends in
    if((unsigned)y >= (unsigned)clip_h) return;
    if(x0 < 0) x0 = 0;
    if(x1 > SCR_W - 1) x1 = SCR_W - 1;
    if(x0 > x1) return;
    uint8_t pat = dither[level][y & 3], *r = fb + y * 16;
    int a = x0 >> 3, b = x1 >> 3;
    uint8_t ma = 0xff << (x0 & 7), mb = 0xff >> (7 - (x1 & 7));
    if(a == b) {
        ma &= mb;
        r[a] = (r[a] & ~ma) | (pat & ma);
        return;
    }
    r[a] = (r[a] & ~ma) | (pat & ma);
    for(int i = a + 1; i < b; i++)
        r[i] = pat;
    r[b] = (r[b] & ~mb) | (pat & mb);
}
static void rect(int x0, int y0, int x1, int y1, int level) {
    for(int y = y0; y <= y1; y++)
        span(y, x0, x1, level);
}

static inline int ifloor(float v) { // for anything near the screen
    return (int)(v + 8192.0f) - 8192;
}

static void line(float x0, float y0, float x1, float y1, bool on) {
    // cut to the window first, so a line from far outside costs nothing
    float t0 = 0, t1 = 1, dx = x1 - x0, dy = y1 - y0;
    const float p[4] = {-dx, dx, -dy, dy};
    const float q[4] = {x0, SCR_W - 1 - x0, y0, clip_h - 1 - y0};
    for(int i = 0; i < 4; i++) {
        if(p[i] == 0) {
            if(q[i] < 0) return;
            continue;
        }
        float t = q[i] / p[i];
        if(p[i] < 0) {
            if(t > t0) t0 = t;
        } else if(t < t1)
            t1 = t;
    }
    if(t0 > t1) return;
    int ax = (int)(x0 + dx * t0 + 0.5f), ay = (int)(y0 + dy * t0 + 0.5f);
    int bx = (int)(x0 + dx * t1 + 0.5f), by = (int)(y0 + dy * t1 + 0.5f);
    int w = bx > ax ? bx - ax : ax - bx, h = by > ay ? by - ay : ay - by;
    int sx = bx > ax ? 1 : -1, sy = by > ay ? 1 : -1, e = w - h;
    for(;;) {
        px(ax, ay, on);
        if(ax == bx && ay == by) return;
        int e2 = e * 2;
        if(e2 > -h) e -= h, ax += sx;
        if(e2 < w) e += w, ay += sy;
    }
}

// Fills a convex shape. A dot is in when its middle is.
static void fill(const float (*p)[2], int n, int level) {
    float top = p[0][1], bot = top;
    for(int i = 1; i < n; i++) {
        if(p[i][1] < top) top = p[i][1];
        if(p[i][1] > bot) bot = p[i][1];
    }
    if(bot < 0 || top > clip_h) return;
    int y0 = top < 0 ? 0 : ifloor(top + 0.5f), y1 = bot > clip_h ? clip_h - 1 : ifloor(bot - 0.5f);
    if(y1 > clip_h - 1) y1 = clip_h - 1;
    float l[SCR_H], r[SCR_H];
    for(int y = y0; y <= y1; y++)
        l[y] = 1000, r[y] = -1000;
    for(int i = 0; i < n; i++) {
        const float *a = p[i], *b = p[i + 1 < n ? i + 1 : 0];
        if(a[1] > b[1]) {
            const float* t = a;
            a = b, b = t;
        }
        int ya = a[1] < 0 ? 0 : a[1] > clip_h ? clip_h : ifloor(a[1] + 0.5f);
        int yb = b[1] < 0 ? -1 : b[1] > clip_h ? clip_h - 1 : ifloor(b[1] - 0.5f);
        if(yb > clip_h - 1) yb = clip_h - 1;
        if(ya > yb) continue;
        float k = (b[0] - a[0]) / (b[1] - a[1]), x = a[0] + (ya + 0.5f - a[1]) * k;
        for(int y = ya; y <= yb; y++, x += k) {
            if(x < l[y]) l[y] = x;
            if(x > r[y]) r[y] = x;
        }
    }
    for(int y = y0; y <= y1; y++) {
        float a = clampf(l[y], -1, SCR_W + 1), b = clampf(r[y], -2, SCR_W);
        span(y, ifloor(a + 0.5f), ifloor(b - 0.5f), level);
    }
}

static void disc(float x, float y, float r, int level) {
    if(r < 0.7f) {
        px(ifloor(x + 0.5f), ifloor(y + 0.5f), level > 0);
        return;
    }
    if(x < -200 || x > 330 || y < -200 || y > 260) return;
    int y0 = ifloor(y - r + 0.5f), y1 = ifloor(y + r + 0.5f);
    if(y0 < 0) y0 = 0;
    if(y1 > clip_h - 1) y1 = clip_h - 1;
    for(int i = y0; i <= y1; i++) {
        float d = i - y, w2 = r * r - d * d;
        if(w2 < 0) continue;
        float w = sqrtf(w2);
        span(
            i, ifloor(clampf(x - w, -1, 129) + 0.5f), ifloor(clampf(x + w, -2, 128) + 0.5f), level);
    }
}
static void circle(float x, float y, float r) {
    static const float C[7] = {1, 0.9239f, 0.7071f, 0.3827f, 0, -0.3827f, -0.7071f};
    for(int i = 0; i < 16; i++) {
        float p[4];
        for(int e = 0; e < 2; e++) {
            int k = (i + e) & 15, s = (k + 12) & 15;
            float c = k <= 6 ? C[k] : k <= 8 ? -C[8 - k] : k <= 14 ? -C[k - 8] : C[1];
            float n = s <= 6 ? C[s] : s <= 8 ? -C[8 - s] : s <= 14 ? -C[s - 8] : C[1];
            p[e * 2] = x + c * r, p[e * 2 + 1] = y + n * r;
        }
        line(p[0], p[1], p[2], p[3], true);
    }
}

int view_text_w(const char* s, int scale) {
    return (int)strlen(s) * 4 * scale - scale;
}
static void text(int x, int y, const char* s, int scale) {
    for(; *s; s++, x += 4 * scale) {
        int c = (uint8_t)*s;
        if(c >= 'a' && c <= 'z') c -= 32;
        if(c <= 32 || c > 127) continue;
        uint16_t bits = FONT3x5[c - 32];
        for(int i = 0; i < 15; i++)
            if(bits >> i & 1)
                for(int k = 0; k < scale * scale; k++)
                    px(x + i % 3 * scale + k % scale, y + i / 3 * scale + k / scale, true);
    }
}
// With a dark patch behind, so it reads over anything
static void label(int cx, int y, const char* s, int scale) {
    int w = view_text_w(s, scale), x = cx - w / 2;
    if(x < 1) x = 1;
    if(x + w > SCR_W - 1) x = SCR_W - 1 - w;
    rect(x - 1, y - 1, x + w, y + 5 * scale, 0);
    text(x, y, s, scale);
}

// ---------------------------------------------------------------- 3D

static inline V3 to_cam(V3 d) {
    return v3(dot(d, cam.r), dot(d, cam.u), dot(d, cam.f));
}
static inline bool project(V3 c, float* x, float* y) {
    if(c.z < NEAR) return false;
    float k = FOCAL / c.z;
    *x = mid_x + c.x * k, *y = mid_y - c.y * k;
    return true;
}

#define MAX_V 190
#define MAX_F 150
static V3 vtx[MAX_V];
static float scr[MAX_V][2];
static struct {
    const Mesh* m;
    float key;
    uint8_t face, base, level;
} queue[MAX_F];
static uint8_t order[MAX_F];
static int nv, nq;
static bool edges;

// Puts a model's near faces in the queue. b turns the model (its axes in the world); size stretches it.
static void mesh_add(const Mesh* m, V3 pos, const Basis* b, float size) {
    if(nv + m->nv > MAX_V) return;
    V3 rel = sub(pos, cam_pos);
    float s = m->scale * size;
    V3 X = to_cam(b->r), Y = to_cam(b->u), Z = to_cam(b->f), T = to_cam(rel);
    X = mul(X, s), Y = mul(Y, s), Z = mul(Z, s);
    int base = nv;
    for(int i = 0; i < m->nv; i++) {
        const int8_t* q = m->v[i];
        V3 p =
            v3(T.x + X.x * q[0] + Y.x * q[1] + Z.x * q[2],
               T.y + X.y * q[0] + Y.y * q[1] + Z.y * q[2],
               T.z + X.z * q[0] + Y.z * q[1] + Z.z * q[2]);
        vtx[nv] = p;
        if(p.z >= NEAR) {
            float k = FOCAL / p.z;
            scr[nv][0] = mid_x + p.x * k, scr[nv][1] = mid_y - p.y * k;
        }
        nv++;
    }
    // the eye and the light as the model sees them, so its faces need no turning
    V3 eye = mul(v3(-dot(rel, b->r), -dot(rel, b->u), -dot(rel, b->f)), 1 / s);
    V3 sun = v3(dot(SUN, b->r), dot(SUN, b->u), dot(SUN, b->f));
    for(int i = 0; i < m->nf && nq < MAX_F; i++) {
        const Face* f = &m->f[i];
        float shade = 0;
        if(f->n > 2) {
            const int8_t* q = m->v[f->v[0]];
            float side = f->nx * (eye.x - q[0]) + f->ny * (eye.y - q[1]) + f->nz * (eye.z - q[2]);
            if(side <= 0 && !(f->flags & F_DOUBLE)) continue;
            shade = (f->nx * sun.x + f->ny * sun.y + f->nz * sun.z) * (1 / 127.0f);
            if(side <= 0) shade = -shade;
        }
        float key = 0;
        bool front = false, off_l = true, off_r = true, off_t = true, off_b = true;
        for(int j = 0; j < f->n; j++) {
            const V3* p = &vtx[base + f->v[j]];
            key += p->z;
            if(p->z < NEAR) {
                off_l = off_r = off_t = off_b = false;
                continue;
            }
            front = true;
            const float* c = scr[base + f->v[j]];
            off_l &= c[0]<0, off_r &= c[0]> SCR_W, off_t &= c[1]<0, off_b &= c[1]> VH;
        }
        if(!front || off_l || off_r || off_t || off_b) continue;
        int l;
        if(f->flags & F_LIT)
            l = 16;
        else if(paper)
            l = shade > 0 ? 5 - (int)(shade * 5) : 8;
        else if(edges)
            l = shade > 0 ? 1 + (int)(shade * 9) : 0;
        else
            l = shade > 0 ? 6 + (int)(shade * 9) : 4;
        queue[nq].m = m, queue[nq].key = key / f->n, queue[nq].face = i, queue[nq].base = base;
        queue[nq].level = l;
        nq++;
    }
}

static void lamp(const Game* g, V3 c, int i, int flags) {
    if(c.z < NEAR) return;
    if(flags & F_BLINK) {
        float p = g->t * 1.1f - i * 0.17f;
        if(p - ifloor(p) > 0.45f) return;
    }
    float x = mid_x + c.x * FOCAL / c.z, y = mid_y - c.y * FOCAL / c.z;
    float r = (flags & F_LIT ? 1.6f : 1.2f) * FOCAL / c.z;
    if(x < -9 || x > SCR_W + 9 || y < -9 || y > SCR_H + 9) return;
    disc(x, y, r > 3 ? 3 : r, 16);
}

// Farthest first, each face over what is behind it.
static void mesh_flush(const Game* g) {
    if(nq > view_queued) view_queued = nq;
    for(int i = 0; i < nq; i++)
        order[i] = i;
    for(int gap = nq > 40 ? 23 : nq > 12 ? 7 : 1; gap > 0; gap = gap == 23 ? 7 : gap == 7 ? 1 : 0)
        for(int i = gap; i < nq; i++) {
            uint8_t v = order[i];
            float k = queue[v].key;
            int j = i;
            for(; j >= gap && queue[order[j - gap]].key < k; j -= gap)
                order[j] = order[j - gap];
            order[j] = v;
        }
    for(int i = 0; i < nq; i++) {
        const Mesh* m = queue[order[i]].m;
        const Face* f = &m->f[queue[order[i]].face];
        int base = queue[order[i]].base, n = 0;
        if(f->n == 1) {
            lamp(g, vtx[base + f->v[0]], queue[order[i]].face, f->flags);
            continue;
        }
        float p[8][2];
        for(int j = 0; j < f->n; j++) { // cut away what is behind the glass
            int a = base + f->v[j], b = base + f->v[j + 1 < f->n ? j + 1 : 0];
            bool ia = vtx[a].z >= NEAR, ib = vtx[b].z >= NEAR;
            if(ia) p[n][0] = scr[a][0], p[n][1] = scr[a][1], n++;
            if(ia != ib && !(f->n == 2 && j == 1)) {
                float t = (NEAR - vtx[a].z) / (vtx[b].z - vtx[a].z), k = FOCAL / NEAR;
                p[n][0] = mid_x + (vtx[a].x + (vtx[b].x - vtx[a].x) * t) * k;
                p[n][1] = mid_y - (vtx[a].y + (vtx[b].y - vtx[a].y) * t) * k;
                n++;
            }
        }
        if(n < 2) continue;
        view_faces++;
        if(n > 2) fill(p, n, queue[order[i]].level);
        if(n == 2 || (edges && (f->flags & F_OUTLINE)))
            for(int j = 0; j < (n == 2 ? 1 : n); j++) {
                int k = j + 1 < n ? j + 1 : 0;
                line(p[j][0], p[j][1], p[k][0], p[k][1], true);
            }
    }
    nv = nq = 0;
}

static const Basis PLAIN = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

static void draw_station(const Game* g, float z) {
    edges = z < 620;
    float s = sinf(g->ring), c = cosf(g->ring);
    Basis turn = {{c, 0, -s}, {0, 1, 0}, {s, 0, c}}, back = {{c, 0, s}, {0, 1, 0}, {-s, 0, c}};
    int parts = station_parts(g->p.sys);
    mesh_add(&STATION, v3(0, 0, 0), &PLAIN, 1);
    if(parts & P_ARRAYS) mesh_add(&ARRAYS, v3(0, 0, 0), &PLAIN, 1);
    if(parts & P_TANKS) mesh_add(&TANKS, v3(0, 0, 0), &PLAIN, 1);
    if(parts & P_RING) mesh_add(&RING, v3(0, 0, 0), &turn, 1);
    if(parts & P_CROWN) mesh_add(&CROWN, v3(0, 0, 0), &back, 1);
    mesh_flush(g);
}

static Basis spun(V3 v, float a) { // turned by a about an axis
    float s = sinf(a), co = cosf(a), o = 1 - co;
    return (Basis){
        {co + v.x * v.x * o, v.y * v.x * o + v.z * s, v.z * v.x * o - v.y * s},
        {v.x * v.y * o - v.z * s, co + v.y * v.y * o, v.z * v.y * o + v.x * s},
        {v.x * v.z * o + v.y * s, v.y * v.z * o - v.x * s, co + v.z * v.z * o}};
}

static void draw_rock(const Game* g, const Rock* k, V3 c) {
    float size = k->r * FOCAL / (c.z > NEAR ? c.z : NEAR);
    if(size < 1.3f) {
        float x, y;
        if(project(c, &x, &y)) disc(x, y, size, paper ? 8 : 12);
        return;
    }
    Basis b = spun(k->axis, g->t * k->spin);
    edges = size > 7;
    mesh_add(k->kind ? &ROCK_B : &ROCK_A, k->pos, &b, k->r / 10);
    mesh_flush(g);
    float x, y;
    if(k->rich && project(c, &x, &y)) // a glint gives a rich seam away
        for(int i = 0; i < 3; i++) {
            float p = g->t * 0.9f + i * 0.37f;
            if(p - ifloor(p) > 0.4f) continue;
            int gx = (int)(x + (i - 1) * size * 0.45f),
                gy = (int)(y + ((i * 2) % 3 - 1) * size * 0.4f);
            for(int j = -2; j < 3; j++)
                px(gx + j, gy, true), px(gx, gy + j, true);
        }
}

static void draw_npc(const Game* g, const Npc* e, V3 c) {
    float x, y;
    if(e->warp_t > 0 && project(c, &x, &y)) { // dropping in: a closing ring, then the ship
        circle(x, y, e->warp_t * 70 * FOCAL / c.z);
        disc(x, y, 9 * FOCAL / c.z, 16);
        if(e->warp_t > 0.3f) return;
    }
    edges = c.z < 170;
    mesh_add(
        e->kind == N_HAULER ? &HAULER :
        e->kind == N_WARDEN ? &WARDEN :
                              &RAIDER,
        e->pos,
        &e->b,
        e->kind == N_REAVER ? 1.5f : 1);
    mesh_flush(g);
    if(e->hit_t > 0 && e->shield > 0 && project(c, &x, &y)) // its shield shows where it was hit
        circle(x, y, npc_radius(e) * 1.35f * FOCAL / c.z);
}

static void draw_pod(const Game* g, const Pod* k, int i, V3 c) {
    float x, y;
    if(k->life < 6 && ((int)(k->life * 5) & 1)) return; // about to be lost
    if(c.z > 160) {
        if(project(c, &x, &y)) disc(x, y, 0.9f, 16);
        return;
    }
    Basis b = spun(v3(0.6f, 0, 0.8f), g->t * 0.9f + i);
    edges = c.z < 110;
    mesh_add(&POD, k->pos, &b, 1);
    mesh_flush(g);
}

static void streak(V3 a, V3 d, bool thick) { // from a (camera space) along d
    V3 b = add(a, d);
    if(a.z < NEAR && b.z < NEAR) return;
    if(a.z < NEAR) a = mad(a, d, (NEAR - a.z) / d.z);
    if(b.z < NEAR) b = mad(a, d, (NEAR - a.z) / d.z * 0.999f);
    float x0, y0, x1, y1;
    if(!project(a, &x0, &y0) || !project(b, &x1, &y1)) return;
    line(x0, y0, x1, y1, true);
    if(thick) line(x0, y0 + 1, x1, y1 + 1, true);
}

// ---------------------------------------------------------------- the sky

#define STARS 210
#define DUST  52
static int8_t star[STARS][3];
static int8_t mote[DUST][3];

static void sky_make(void) {
    uint32_t r = 0x9e3779b9;
    for(int i = 0; i < STARS + DUST; i++) {
        float v[3];
        for(int k = 0; k < 3; k++) {
            r ^= r << 13, r ^= r >> 17, r ^= r << 5;
            v[k] = (float)(int8_t)(r >> 11);
        }
        V3 n = v3(v[0], v[1], v[2]);
        int8_t* o = i < STARS ? star[i] : mote[i - STARS];
        if(i < STARS) n = mul(norm(n), 127);
        o[0] = (int8_t)n.x, o[1] = (int8_t)n.y, o[2] = (int8_t)n.z;
    }
}

// Every system has its own light and its own world to look at.
static void sky_for(int sys) {
    static const uint8_t STAR_R[5] = {7, 8, 9, 8, 11};
    const System* s = &SYSTEMS[sys];
    uint32_t h = hash3(2, sys, 77, 0);
    float a = (h & 255) * (6.2832f / 256), side = h >> 8 & 1 ? 1 : -1;
    float b = a + side * (0.8f + (h >> 9 & 127) * (1.4f / 128));
    SUN = norm(v3(sinf(a) * 0.9f, 0.25f + (h >> 16 & 31) * 0.01f, cosf(a) * 0.9f));
    WORLD = norm(v3(sinf(b), -0.25f + (h >> 21 & 31) * 0.01f, cosf(b)));
    sun_r = STAR_R[s->star];
    world_r = s->world == W_GAS ? 25 : 15 + (h >> 26 & 7);
    world_type = s->world, world_ring = s->ring;
}

static void draw_world(float x, float y) {
    // A disc with day on the side that faces the sun. d is how far a dot leans that way.
    const float R = world_r;
    V3 s = to_cam(SUN);
    for(int half = 0; half < 2; half++) {
        // the ring goes round it: the far side first, the near side over the top
        for(int i = 0; world_ring && i < 48; i++) {
            float a = (i + 0.5f) * (3.1416f / 48), c = cosf(a),
                  n = sinf(a) * (half ? 0.32f : -0.32f);
            for(int k = 0; k < 3; k++) {
                float q = R * (1.45f + k * 0.17f);
                px(ifloor(x + c * q + n * q * 0.35f), ifloor(y + n * q - c * q * 0.2f), true);
            }
        }
        if(half) break;
        for(int iy = ifloor(y - R); iy <= y + R; iy++) {
            if((unsigned)iy >= (unsigned)clip_h) continue;
            float ny = (y - iy) / R, w2 = 1 - ny * ny;
            if(w2 <= 0) continue;
            float wide = sqrtf(w2);
            int a = ifloor(x - wide * R + 0.5f), b = ifloor(x + wide * R + 0.5f);
            span(iy, a, b, 0);
            int lift = 0;
            if(world_type == W_GAS) lift = (int)((ny + 1) * 4.5f) & 1 ? 3 : -2; // bands
            if(world_type == W_ICE) lift = 3;
            if(world_type == W_LAVA) lift = -2;
            for(int ix = a < 0 ? 0 : a; ix <= b && ix < SCR_W; ix++) {
                float nx = (ix - x) / R, z2 = w2 - nx * nx, d = nx * s.x + ny * s.y;
                float lim = s.z * s.z * (z2 > 0 ? z2 : 0);
                // sun behind us: the middle is in daylight too. Sun beyond: only a crescent.
                bool day = s.z < 0 ? d > 0 || d * d < lim : d > 0 && d * d > lim;
                if(paper) day = !day;
                if(day && (dither[(d > 0.55f ? 9 : 5) + lift][iy & 3] >> (ix & 7) & 1))
                    px(ix, iy, true);
            }
        }
        circle(x, y, R);
    }
}

static void draw_sky(const Game* g) {
    static int was = -1;
    if(was != g->p.sys) sky_for(was = g->p.sys);
    float pull = g->charge > 0 ? 1 - g->charge / 3 : 0; // the stars draw out before a jump
    for(int i = 0; i < STARS; i++) {
        V3 c = to_cam(v3(star[i][0], star[i][1], star[i][2]));
        float x, y;
        if(c.z < 40 || !project(c, &x, &y)) continue;
        int ix = ifloor(x + 0.5f), iy = ifloor(y + 0.5f);
        if(pull > 0) {
            float k = 1 + pull * pull * 0.7f;
            line(x, y, mid_x + (x - mid_x) * k, mid_y + (y - mid_y) * k, true);
            continue;
        }
        px(ix, iy, true);
        if(i % 14 == 0)
            px(ix - 1, iy, true), px(ix + 1, iy, true), px(ix, iy - 1, true), px(ix, iy + 1, true);
        else if(i % 4 == 0)
            px(ix + 1, iy, true);
    }
    float x, y;
    if(project(mul(to_cam(SUN), 100), &x, &y)) {
        disc(x, y, sun_r, paper ? 2 : 3);
        disc(x, y, sun_r * 0.67f, paper ? 0 : 8);
        disc(x, y, sun_r * 0.45f, paper ? 0 : 16);
        if(paper) circle(x, y, sun_r * 0.45f);
    }
    V3 w = mul(to_cam(WORLD), 100);
    if(project(w, &x, &y) && x > -60 && x < SCR_W + 60 && y > -40 && y < clip_h + 40)
        draw_world(x, y);
    // Motes that hang in space: they are what shows speed.
    const float BOX = 150;
    V3 v = to_cam(mul(g->vel, -0.055f));
    for(int i = 0; i < DUST; i++) {
        float d[3] = {
            mote[i][0] * (BOX / 256) - cam_pos.x,
            mote[i][1] * (BOX / 256) - cam_pos.y,
            mote[i][2] * (BOX / 256) - cam_pos.z};
        for(int k = 0; k < 3; k++)
            d[k] -= BOX * (float)ifloor(d[k] / BOX + 0.5f);
        V3 c = to_cam(v3(d[0], d[1], d[2]));
        if(c.z < NEAR || c.z > 70) continue;
        streak(c, mul(v, -1), false);
    }
}

// ---------------------------------------------------------------- the things in space, farthest first

enum {
    I_STATION,
    I_ROCK,
    I_NPC,
    I_POD,
    I_BOLT,
    I_PART,
    I_BLAST
};

static void draw_space(const Game* g) {
    struct {
        V3 c;
        uint8_t kind, i;
    } it[MAX_ROCK + MAX_BOLT + MAX_PART + MAX_BLAST + MAX_NPC + MAX_POD + 1];
    int n = 0;
#define ITEM(k, idx, at, r)                                            \
    do {                                                               \
        V3 c_ = to_cam(sub(at, cam_pos));                              \
        if(c_.z > -(r)) it[n].c = c_, it[n].kind = k, it[n++].i = idx; \
    } while(0)
    ITEM(I_STATION, 0, v3(0, 0, 0), STATION_R);
    for(int i = 0; i < MAX_ROCK; i++)
        if(g->rocks[i].r > 0) ITEM(I_ROCK, i, g->rocks[i].pos, g->rocks[i].r * 1.3f);
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind) ITEM(I_NPC, i, g->npc[i].pos, 34);
    for(int i = 0; i < MAX_POD; i++)
        if(g->pods[i].life > 0) ITEM(I_POD, i, g->pods[i].pos, 6);
    for(int i = 0; i < MAX_BOLT; i++)
        if(g->bolts[i].life > 0) ITEM(I_BOLT, i, g->bolts[i].pos, 30);
    for(int i = 0; i < MAX_PART; i++)
        if(g->parts[i].life > 0) ITEM(I_PART, i, g->parts[i].pos, 0);
    for(int i = 0; i < MAX_BLAST; i++)
        if(g->blasts[i].size > 0) ITEM(I_BLAST, i, g->blasts[i].pos, 0);
    uint8_t ord[COUNT(it)];
    for(int i = 0; i < n; i++) {
        int j = i;
        for(; j > 0 && it[ord[j - 1]].c.z < it[i].c.z; j--)
            ord[j] = ord[j - 1];
        ord[j] = i;
    }
    for(int q = 0; q < n; q++) {
        int i = it[ord[q]].i;
        V3 c = it[ord[q]].c;
        float x, y;
        switch(it[ord[q]].kind) {
        case I_STATION:
            draw_station(g, c.z);
            break;
        case I_ROCK:
            draw_rock(g, &g->rocks[i], c);
            break;
        case I_NPC:
            draw_npc(g, &g->npc[i], c);
            break;
        case I_POD:
            draw_pod(g, &g->pods[i], i, c);
            break;
        case I_BOLT: {
            const Bolt* b = &g->bolts[i];
            V3 v = to_cam(sub(b->vel, g->vel));
            if(b->homing && project(c, &x, &y)) disc(x, y, 1.8f * FOCAL / c.z + 1, 16);
            streak(c, mul(v, b->side ? -0.05f : -0.065f), c.z < 170);
            break;
        }
        case I_PART:
            if(!project(c, &x, &y)) break;
            if(c.z < 110 && g->parts[i].life > 0.25f)
                streak(c, mul(to_cam(sub(g->parts[i].vel, g->vel)), 0.06f), false);
            else
                disc(x, y, 0.5f, 16);
            break;
        case I_BLAST: {
            const Blast* b = &g->blasts[i];
            if(!project(c, &x, &y) || x < -90 || x > 220 || y < -90 || y > 160) break;
            float r = b->size * FOCAL / c.z, out = 1 - (1 - b->t) * (1 - b->t);
            if(r > 90) r = 90;
            if(b->t < 0.18f)
                disc(x, y, r * (0.5f + b->t * 2), 16);
            else {
                disc(x, y, r * 0.85f * (1 - b->t * 0.6f), (int)((1 - b->t) * 13));
                circle(x, y, r * (0.6f + out * 0.9f));
            }
            break;
        }
        }
    }
}

// ---------------------------------------------------------------- the cockpit

static void hline(int x0, int x1, int y) {
    rect(x0, y, x1, y, 16);
}

static void range_str(char* s, int cap, float d) {
    if(d < 1000)
        snprintf(s, cap, "%dM", (int)d);
    else
        snprintf(s, cap, "%d.%dK", (int)(d / 1000), (int)(d / 100) % 10);
}

static const char* target_name(const Game* g) {
    if(g->target == T_NPC) return npc_name(&g->npc[g->target_i]);
    if(g->target == T_POD) return "CARGO";
    if(g->target == T_ROCK) return g->rocks[g->target_i].rich ? "RICH ORE" : "ROCK";
    return len(g->pos) < 420 ? "BAY" : "STATION";
}
static bool foe_marked(const Game* g) {
    return g->target == T_NPC && npc_hostile(g, &g->npc[g->target_i]);
}

static void draw_marker(const Game* g) {
    V3 pos, vel;
    float r;
    if(!target_info(g, &pos, &vel, &r)) return;
    V3 rel = sub(pos, g->pos), c = to_cam(rel);
    float d = len(rel), x, y;
    char s[16];
    if(g->target == T_POD)
        snprintf(s, sizeof(s), "%s", GOOD_NAME[g->pods[g->target_i].good]);
    else
        range_str(s, sizeof(s), d);
    if(project(c, &x, &y) && x > 3 && x < SCR_W - 4 && y > 3 && y < VH - 4) {
        float half = r * 1.15f * FOCAL / c.z;
        if(half < 5) half = 5;
        if(half < 25) { // corners round it, unless it fills the view
            int x0 = (int)(x - half), x1 = (int)(x + half), y0 = (int)(y - half),
                y1 = (int)(y + half);
            for(int k = 0; k < 3; k++) {
                px(x0 + k, y0, true), px(x1 - k, y0, true), px(x0 + k, y1, true),
                    px(x1 - k, y1, true);
                px(x0, y0 + k, true), px(x1, y0 + k, true), px(x0, y1 - k, true),
                    px(x1, y1 - k, true);
            }
            int ly = y1 + 3;
            int lx = (int)x;
            if(ly > VH - 13)
                ly = (int)y - 2,
                lx = x1 + 5 + view_text_w(s, 1) / 2; // no room under it: beside it
            if(lx > SCR_W - 12) lx = x0 - 5 - view_text_w(s, 1) / 2;
            label(lx, ly, s, 1);
            if(g->target == T_NPC && y0 > 3) { // what it has left: hull, then shield
                const Npc* e = &g->npc[g->target_i];
                int w = (int)(half + 0.5f), all = 2 * w + 1;
                int h = (int)(all * e->hull / e->hull0 + 0.99f),
                    sh = (int)(all * e->shield / e->shield0 + 0.99f);
                rect((int)x - w, y0 - 3, (int)x + w, y0 - 2, 0);
                span(y0 - 2, (int)x - w, (int)x - w + h - 1, 16);
                span(y0 - 3, (int)x - w, (int)x - w + sh - 1, 8);
            }
        }
        if(foe_marked(g) && d < 480) { // shoot here
            float lx, ly;
            if(project(
                   to_cam(sub(lead_point(g->pos, g->vel, pos, vel, BOLT_SPEED), g->pos)),
                   &lx,
                   &ly)) {
                int a = ifloor(lx + 0.5f), b = ifloor(ly + 0.5f);
                static const int8_t O[8][2] = {
                    {-1, -2}, {0, -2}, {1, -2}, {-2, 0}, {2, 0}, {-1, 2}, {0, 2}, {1, 2}};
                for(int k = 0; k < 8; k++)
                    px(a + O[k][0], b + O[k][1], true);
                px(a - 2, b - 1, true), px(a + 2, b - 1, true), px(a - 2, b + 1, true),
                    px(a + 2, b + 1, true);
            }
        }
        return;
    }
    // out of sight: an arrow at the edge of the window, the way to turn
    float l = sqrtf(c.x * c.x + c.y * c.y);
    if(l < 0.01f) c.x = 1, c.y = 0, l = 1;
    float ux = c.x / l, uy = -c.y / l, k = 1 / sqrtf(ux * ux / (46 * 46) + uy * uy / (18 * 18));
    x = 64 + ux * k, y = 25 + uy * k;
    if(foe_marked(g) && ((int)(g->t * 6) & 1)) return;
    float tri[3][2] = {
        {x + ux * 5, y + uy * 5}, {x - uy * 3.5f, y + ux * 3.5f}, {x + uy * 3.5f, y - ux * 3.5f}};
    fill(tri, 3, 16);
    label((int)(x - ux * 11), (int)(y - uy * 6) - 2, s, 1);
}

static void draw_sight(const Game* g) {
    V3 p, v;
    float r;
    bool hot = false;
    if(foe_marked(g) && target_info(g, &p, &v, &r)) {
        V3 to = norm(sub(lead_point(g->pos, g->vel, p, v, BOLT_SPEED), g->pos));
        hot = dot(to, g->b.f) > 0.996f && len(sub(p, g->pos)) < 480;
    }
    int x = (int)mid_x, y = (int)mid_y;
    for(int k = 3; k < (hot ? 7 : 5); k++)
        px_xor(x - k, y), px_xor(x + k, y), px_xor(x, y - k), px_xor(x, y + k);
    px_xor(x, y);
}

// Round scope. The middle is dead ahead and the rim is behind, so turning towards a mark brings it in.
static void scope_mark(V3 rel, int kind, bool foe, float t) {
    V3 c = to_cam(norm(rel));
    float flat = sqrtf(c.x * c.x + c.y * c.y), a = atan2f(flat, c.z) * (7.0f / 3.1416f);
    if(flat < 0.001f) flat = 1;
    int x = 64 + ifloor(c.x / flat * a + 0.5f), y = 54 - ifloor(c.y / flat * a + 0.5f);
    if(kind == T_STATION) {
        px(x - 1, y, true), px(x + 1, y, true), px(x, y - 1, true), px(x, y + 1, true);
    } else if(foe) {
        if((int)(t * 5) & 1)
            px(x, y, true), px(x + 1, y, true), px(x, y + 1, true), px(x + 1, y + 1, true);
    } else {
        px(x, y, true);
    }
}

static void gauge(int x, int y, float part, int n) {
    int full = (int)(part * n + 0.95f);
    for(int i = 0; i < n; i++)
        for(int k = 0; k < 3; k++) {
            if(i < full)
                rect(x + i * 4, y, x + i * 4 + 2, y + 2, 16);
            else
                px(x + i * 4 + 1, y + 1, true);
        }
}

static void icon(int x, int y, uint16_t bits) { // 3x3
    for(int i = 0; i < 9; i++)
        if(bits >> i & 1) px(x + i % 3, y + i / 3, true);
}

static void draw_cockpit(const Game* g) {
    // window struts, with the frame dark outside them
    for(int y = 0; y < 24; y++) {
        int w = (24 - y) * 13 / 24;
        span(y, 0, w - 1, 0), span(y, SCR_W - w, SCR_W - 1, 0);
        px(w, y, true), px(SCR_W - 1 - w, y, true);
        if(w > 3) px(w - 3, y, (y & 3) != 3), px(SCR_W + 2 - w, y, (y & 3) != 3);
    }
    // where the last hit came from
    if(g->shield_t > 0 || g->hull_t > 0) {
        V3 c = to_cam(g->hit_from);
        int l = g->hull_t > 0 ? 12 : (int)(g->shield_t * 28), w = g->hull_t > 0 ? 9 : 6;
        if(l > 16) l = 16;
        if(fabsf(c.x) > fabsf(c.y)) {
            for(int y = 0; y < VH; y++) {
                int k = w - (y - 25) * (y - 25) * w / 676;
                if(c.x > 0)
                    span(y, SCR_W - k, SCR_W - 1, l);
                else
                    span(y, 0, k - 1, l);
            }
        } else {
            for(int k = 0; k < w; k++) {
                int in = 20 + k * 6;
                span(c.y > 0 ? k : VH - 1 - k, in, SCR_W - 1 - in, l);
            }
        }
    }
    clip_h = SCR_H;
    rect(0, VH, SCR_W - 1, SCR_H - 1, 0);
    hline(0, SCR_W - 1, VH);
    // scope
    for(int y = 45; y < SCR_H; y++) {
        int d = y - 54, w = 9;
        while(w * w + d * d > 92)
            w--;
        span(y, 64 - w, 64 + w, 0);
    }
    static const uint8_t RIM[13][2] = {
        {9, 0},
        {9, 1},
        {9, 2},
        {9, 3},
        {8, 4},
        {8, 5},
        {7, 6},
        {6, 7},
        {5, 8},
        {4, 8},
        {3, 9},
        {2, 9},
        {1, 9}};
    for(int i = 0; i < 13; i++) {
        int a = RIM[i][0], b = RIM[i][1];
        px(64 + a, 54 + b, true), px(64 - a, 54 + b, true), px(64 + a, 54 - b, true),
            px(64 - a, 54 - b, true);
    }
    px(64, 45, true), px(64, 63, true), px(64, 47, true), px(64, 61, true), px(57, 54, true),
        px(71, 54, true);
    scope_mark(sub(v3(0, 10, 0), g->pos), T_STATION, false, g->t);
    V3 p, vel;
    float r;
    bool have = target_info(g, &p, &vel, &r);
    if(have && g->target >= T_POD) scope_mark(sub(p, g->pos), g->target, false, g->t);
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind)
            scope_mark(sub(g->npc[i].pos, g->pos), T_NPC, npc_hostile(g, &g->npc[i]), g->t);
    // shield, hull, power
    float hull = g->hull / HULLS[g->p.ship].hull;
    bool low = hull < 0.3f && ((int)(g->t * 4) & 1);
    icon(1, 53, 0x0bf), icon(1, 57, 0x0ba), icon(1, 61, 0x0f2 | 1 << 2);
    gauge(6, 53, g->shield / shield_max(&g->p), 11);
    if(!low) gauge(6, 57, hull, 11);
    gauge(6, 61, g->power / POWER_MAX, 11);
    // speed over throttle and missiles, and what the marker is on
    char s[8];
    snprintf(s, sizeof(s), "%d", (int)(len(g->vel) + 0.5f));
    text(126 - view_text_w(s, 1), 53, s, 1);
    if(have) text(79, 53, target_name(g), 1);
    gauge(79, 60, g->thr, 8);
    for(int i = 0; i < HULLS[g->p.ship].missiles; i++) {
        int x = 125 - i * 2;
        if(i < g->p.missiles)
            rect(x, 60, x, 62, 16);
        else
            px(x, 62, true);
    }
}

// ---------------------------------------------------------------- the map and the shipyard

#define MAP_K 1.62f // dots a light year
static float map_x(int s) {
    return 2 + (SYSTEMS[s].x + 2214) * (MAP_K / 100);
}
static float map_y(int s) {
    return 61 - (SYSTEMS[s].y + 1485) * (MAP_K / 100);
}

static void draw_map(const Game* g) {
    const Pilot* p = &g->p;
    const System* s = &SYSTEMS[g->sel];
    char b[40];
    bool blink = (int)(g->t * 3) & 1;
    circle(map_x(p->sys), map_y(p->sys), jump_range(p) * MAP_K);
    rect(70, 0, SCR_W - 1, SCR_H - 1, 0);
    for(int i = 0, a = p->sys; g->hops != NONE && i < g->hops && i < COUNT(g->path);
        a = g->path[i++])
        line(map_x(a), map_y(a), map_x(g->path[i]), map_y(g->path[i]), true);
    for(int i = 0; i < SYSTEM_COUNT; i++) {
        int x = ifloor(map_x(i) + 0.5f), y = ifloor(map_y(i) + 0.5f);
        px(x, y, true);
        if(p->seen >> i & 1) px(x + 1, y, true), px(x, y + 1, true), px(x + 1, y + 1, true);
    }
    for(int i = 0; i < JOBS; i++) // where a contract ends
        if(p->jobs[i].key && p->jobs[i].type != M_HUNT) {
            int x = ifloor(map_x(p->jobs[i].to) + 0.5f), y = ifloor(map_y(p->jobs[i].to) + 0.5f);
            if(blink)
                for(int k = -2; k < 4; k++)
                    px(x + k, y - 3, true);
        }
    int x = ifloor(map_x(p->sys) + 0.5f), y = ifloor(map_y(p->sys) + 0.5f);
    if(blink) rect(x - 1, y - 1, x + 2, y + 2, 16);
    x = ifloor(map_x(g->sel) + 0.5f), y = ifloor(map_y(g->sel) + 0.5f);
    for(int k = 0; k < 2; k++)
        for(int c = 0; c < 4; c++) {
            int sx = c & 1 ? 4 : -3, sy = c & 2 ? 4 : -3;
            px(x + sx + (c & 1 ? -k : k), y + sy, true),
                px(x + sx, y + sy + (c & 2 ? -k : k), true);
        }
    rect(69, 0, 69, SCR_H - 1, 8);
    text(72, 1, s->name, 1);
    if(p->dest == g->sel) text(119, 1, "<<", 1);
    hline(72, SCR_W - 2, 7);
    text(72, 10, ECON_NAME[s->econ], 1);
    snprintf(b, sizeof(b), "%s T%d", SEC_NAME[s->sec], s->tech);
    text(72, 17, b, 1);
    const char* foot = NULL;
    if(g->sel == p->sys) {
        text(72, 24, "YOU ARE HERE", 1);
        snprintf(b, sizeof(b), "FUEL %d.%dLY", p->fuel / 10, p->fuel % 10);
        text(72, 31, b, 1);
        if(p->dest != NONE) foot = "OK CLEARS IT";
    } else {
        int d = (int)(sys_dist(p->sys, g->sel) * 10 + 0.5f);
        if(g->hops == NONE)
            snprintf(b, sizeof(b), "%d.%dLY", d / 10, d % 10);
        else
            snprintf(
                b, sizeof(b), "%d.%dLY %d HOP%s", d / 10, d % 10, g->hops, g->hops > 1 ? "S" : "");
        text(72, 24, b, 1);
        if(g->hops == NONE)
            text(72, 31, "BEYOND DRIVE", 1);
        else if(sys_dist(p->sys, g->path[0]) * 10 > p->fuel)
            text(72, 31, "REFUEL FIRST", 1);
        else if(g->tip != NONE) {
            text(72, 31, "BEST CARGO", 1);
            text(72, 38, GOOD_NAME[g->tip], 1);
            snprintf(b, sizeof(b), "+%d A TONNE", g->tip_gain);
            text(72, 45, b, 1);
        }
        if(g->hops != NONE) foot = p->dest == g->sel ? "OK CLEARS IT" : "OK SETS COURSE";
    }
    hline(72, SCR_W - 2, 54);
    if(g->msg_t > 0) foot = g->msg;
    if(foot) text(72, 57, foot, 1);
}

static void draw_yard(const Game* g) {
    static const Mesh* const SHIP[HULL_COUNT] = {&SHIP_WREN, &SHIP_HERON, &SHIP_SHRIKE};
    const Hull* h = &HULLS[g->cursor];
    char b[60];
    // the ship on a turntable
    mid_x = 92, mid_y = 26;
    cam_pos = v3(0, 19, -44);
    cam.f = norm(sub(v3(0, 0.5f, 0), cam_pos)), cam.r = v3(1, 0, 0), cam.u = cross(cam.f, cam.r);
    SUN = norm(v3(-0.5f, 0.8f, -0.4f));
    edges = true;
    Basis turn = spun(v3(0, 1, 0), g->t * 0.7f + 2.5f);
    static const float SIZE[HULL_COUNT] = {1.55f, 1.15f, 1.35f};
    mesh_add(SHIP[g->cursor], v3(0, 0, 0), &turn, SIZE[g->cursor]);
    mesh_flush(g);
    text(2, 2, h->name, 2);
    text(2, 14, h->role, 1);
    Pilot n = g->p;
    n.ship = g->cursor;
    const char* const NAME[5] = {"HOLD", "HULL", "SHIELD", "SPEED", "MISSILES"};
    const int V[5] = {cargo_cap(&n), h->hull, shield_max(&n), h->speed, h->missiles};
    for(int i = 0; i < 5; i++) {
        text(2, 22 + i * 6, NAME[i], 1);
        snprintf(b, sizeof(b), "%d", V[i]);
        text(52 - view_text_w(b, 1), 22 + i * 6, b, 1);
    }
    hline(0, SCR_W - 1, 53);
    const char* why = ship_block(&g->p, g->cursor);
    int32_t cost = ship_cost(&g->p, g->cursor);
    if(g->msg_t > 0)
        snprintf(b, sizeof(b), "%s", g->msg);
    else if(g->cursor == g->p.ship)
        snprintf(b, sizeof(b), "YOU FLY THIS ONE");
    else if(g->sure)
        snprintf(b, sizeof(b), "PRESS OK AGAIN TO BUY");
    else if(cost < 0)
        snprintf(b, sizeof(b), "%ld CR BACK%s%s", (long)-cost, why ? ": " : "", why ? why : "");
    else
        snprintf(b, sizeof(b), "%ld CR%s%s", (long)cost, why ? ": " : "", why ? why : "");
    text(2, 57, b, 1);
    snprintf(b, sizeof(b), "%d/%d", g->cursor + 1, HULL_COUNT);
    text(126 - view_text_w(b, 1), 57, b, 1);
}

static void draw_logo(int y) {
    int x = (SCR_W - LOGO_W) / 2;
    rect(0, y - 3, SCR_W - 1, y + 10, 0);
    for(int r = 0; r < 8; r++) {
        for(int i = 0; i < LOGO_W; i++)
            if(LOGO[r][i >> 5] >> (i & 31) & 1) px(x + i, y + r, true);
        if(r & 1) { // the wake
            hline(2 + r, x - 6 + r / 2, y + r);
            hline(x + LOGO_W + 5 - r / 2, SCR_W - 3 - r, y + r);
        }
    }
    hline(0, SCR_W - 1, y - 4), hline(0, SCR_W - 1, y + 11);
}

void view_render(const Game* g, uint8_t* out) {
    static bool ready;
    if(!ready) dither_make(), sky_make(), ready = true;
    fb = out;
    memset(fb, 0, FB_SIZE);
    view_faces = view_queued = 0;
    paper = g->opt & OPT_PAPER;
    if(g->ui == UI_MAP || g->ui == UI_SHIPS) {
        clip_h = SCR_H;
        if(g->ui == UI_MAP)
            draw_map(g);
        else
            draw_yard(g), sky_for(g->p.sys);
        return;
    }
    if(g->ui >= UI_PAGES) return; // ui.c's
    bool fly = g->ui != UI_TITLE;
    clip_h = fly ? VH : SCR_H;
    mid_x = 64, mid_y = fly ? 25 : 38;
    if(g->shake > 0) {
        int k = (int)(g->t * 40);
        mid_x += ((k * 7) & 3) - 1.5f, mid_y += ((k * 5) & 3) - 1.5f;
    }
    // the head leans with the turn
    float s = sinf(g->bank), c = cosf(g->bank);
    cam_pos = g->pos;
    cam.f = g->b.f;
    cam.r = mad(mul(g->b.r, c), g->b.u, -s);
    cam.u = mad(mul(g->b.u, c), g->b.r, s);
    draw_sky(g);
    draw_space(g);
    if(!fly) {
        draw_logo(6);
        label(64, 57, g->has_save ? "OK TO FLY ON" : "OK TO BEGIN", 1);
        return;
    }
    if(g->ui == UI_LOST) {
        clip_h = SCR_H;
        rect(0, VH, SCR_W - 1, SCR_H - 1, 0);
        hline(0, SCR_W - 1, VH);
        if(g->lost_t > 0.8f) {
            char b[40];
            label(64, 16, "SHIP LOST", 2);
            snprintf(b, sizeof(b), "BACK TO %s", SYSTEMS[g->p.sys].name);
            label(64, 31, b, 1);
        }
        if(g->lost_t > 1.2f) label(64, 55, "OK FOR A NEW SHIP", 1);
        return;
    }
    if(g->flash > 0) { // light spilling in after a jump
        int l = g->flash >= 1 ? 16 : (int)(g->flash * 16);
        for(int y = 0; y < VH; y++)
            for(int x = 0; x < 16; x++)
                fb[y * 16 + x] |= dither[l][y & 3];
    }
    draw_marker(g);
    draw_sight(g);
    char b[20];
    if(g->msg_t > 0) label(64, 2, g->msg, 1);
    if(g->charge > 0) {
        snprintf(b, sizeof(b), "JUMP IN %d.%d", (int)g->charge, (int)(g->charge * 10) % 10);
        label(64, 10, b, 1);
    } else if(g->autodock)
        label(64, 10, "AUTO", 1);
    else if(g->wanted && ((int)(g->t * 2) & 1))
        label(64, 10, "WANTED", 1);
    if(g->ui == UI_DOCKING) { // the bay doors
        int in = (int)(g->lost_t * 31);
        if(in > 25) in = 25;
        rect(0, 0, SCR_W - 1, in, 0), rect(0, VH - 1 - in, SCR_W - 1, VH - 1, 0);
        hline(0, SCR_W - 1, in), hline(0, SCR_W - 1, VH - 1 - in);
    }
    draw_cockpit(g);
}

void view_pages(const uint8_t* in, uint8_t* pages, bool dark, bool flip) {
    for(int row = 0; row < 8; row++)
        for(int col = 0; col < 16; col++) {
            const uint8_t* p = in + row * 128 + col;
            uint64_t x = 0;
            for(int i = 7; i >= 0; i--)
                x = x << 8 | p[i * 16];
            if(dark) x = ~x;
            // turn an 8x8 block of bits on its side
            uint64_t t = (x ^ (x >> 7)) & 0x00AA00AA00AA00AAull;
            x ^= t ^ (t << 7);
            t = (x ^ (x >> 14)) & 0x0000CCCC0000CCCCull;
            x ^= t ^ (t << 14);
            t = (x ^ (x >> 28)) & 0x00000000F0F0F0F0ull;
            x ^= t ^ (t << 28);
            for(int i = 0; i < 8; i++, x >>= 8) {
                uint8_t b = (uint8_t)x;
                int at = row * 128 + col * 8 + i;
                if(flip) {
                    b = (b >> 4) | (b << 4);
                    b = (b >> 2 & 0x33) | (b & 0x33) << 2;
                    b = (b >> 1 & 0x55) | (b & 0x55) << 1;
                    at = 1023 - at;
                }
                pages[at] = b;
            }
        }
}
