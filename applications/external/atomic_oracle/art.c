/* SPDX-License-Identifier: MIT */
#include "art.h"

#include <math.h>
#include <stdint.h>

#define DEG2RAD 0.01745329f

void art_trefoil(Canvas* canvas, int32_t cx, int32_t cy, int32_t r, float rot_deg) {
    float r_hub = r * 0.22f;
    float r_in = r * 0.36f;
    for(int32_t y = -r; y <= r; y++) {
        for(int32_t x = -r; x <= r; x++) {
            float d = sqrtf((float)(x * x + y * y));
            if(d > r) continue;
            bool on = false;
            if(d <= r_hub) {
                on = true;
            } else if(d >= r_in) {
                float a = atan2f((float)-y, (float)x) * 57.29578f - rot_deg;
                a = fmodf(a, 120.0f);
                if(a < 0) a += 120.0f;
                on = a < 60.0f;
            }
            if(on) canvas_draw_dot(canvas, cx + x, cy + y);
        }
    }
}

/* Shapes are described in unit coordinates, y pointing down. */
typedef struct {
    float x, y;
} P2;

typedef struct {
    int32_t cx, cy, r;
    float c, s; /* rotation */
} Xf;

static int32_t px(const Xf* t, P2 p) {
    return t->cx + (int32_t)lroundf((p.x * t->c - p.y * t->s) * t->r);
}
static int32_t py(const Xf* t, P2 p) {
    return t->cy + (int32_t)lroundf((p.x * t->s + p.y * t->c) * t->r);
}

static void line(Canvas* canvas, const Xf* t, P2 a, P2 b) {
    canvas_draw_line(canvas, px(t, a), py(t, a), px(t, b), py(t, b));
}

static void edges(Canvas* canvas, const Xf* t, const P2* v, const uint8_t (*e)[2], int n) {
    for(int i = 0; i < n; i++)
        line(canvas, t, v[e[i][0]], v[e[i][1]]);
}

/* Scanline fill of a convex polygon given in unit coordinates. */
static void fill_convex(Canvas* canvas, const Xf* t, const P2* v, int n) {
    int32_t xs[8], ys[8];
    int32_t ymin = INT32_MAX, ymax = INT32_MIN;
    for(int i = 0; i < n && i < 8; i++) {
        xs[i] = px(t, v[i]);
        ys[i] = py(t, v[i]);
        if(ys[i] < ymin) ymin = ys[i];
        if(ys[i] > ymax) ymax = ys[i];
    }
    for(int32_t y = ymin; y <= ymax; y++) {
        int32_t lo = INT32_MAX, hi = INT32_MIN;
        for(int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            int32_t y0 = ys[i], y1 = ys[j];
            if((y < y0 && y < y1) || (y > y0 && y > y1)) continue;
            int32_t x;
            if(y0 == y1) {
                x = xs[i];
                if(xs[j] < lo) lo = xs[j];
                if(xs[j] > hi) hi = xs[j];
            } else {
                x = xs[i] + (xs[j] - xs[i]) * (y - y0) / (y1 - y0);
            }
            if(x < lo) lo = x;
            if(x > hi) hi = x;
        }
        if(lo <= hi) canvas_draw_line(canvas, lo, y, hi, y);
    }
}

static P2 polar(float r, float deg) {
    P2 p = {r * cosf(deg * DEG2RAD), r * sinf(deg * DEG2RAD)};
    return p;
}

static void pip(Canvas* canvas, const Xf* t, P2 p) {
    if(t->r >= 14)
        canvas_draw_box(canvas, px(t, p) - 1, py(t, p) - 1, 2, 2);
    else
        canvas_draw_dot(canvas, px(t, p), py(t, p));
}

static void die_d4(Canvas* canvas, const Xf* t) {
    static const P2 v[] = {{0, -1}, {-0.95f, 0.75f}, {0.95f, 0.75f}, {0, 0.3f}};
    static const uint8_t e[][2] = {{0, 1}, {1, 2}, {2, 0}, {3, 0}, {3, 1}, {3, 2}};
    edges(canvas, t, v, e, 6);
}

static void die_d6(Canvas* canvas, const Xf* t) {
    /* Isometric cube: hexagon outline, inner "Y" */
    P2 v[7];
    for(int i = 0; i < 6; i++)
        v[i] = polar(1.0f, -90.0f + 60.0f * i);
    v[6] = (P2){0, 0};
    static const uint8_t e[][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 0}, {6, 5}, {6, 1}, {6, 3}};
    edges(canvas, t, v, e, 9);
    /* Pips: 1 on top, 2 on the left face, 3 on the right face */
    pip(canvas, t, (P2){0, -0.5f});
    pip(canvas, t, (P2){-0.61f, -0.05f});
    pip(canvas, t, (P2){-0.26f, 0.55f});
    pip(canvas, t, (P2){0.22f, 0.13f});
    pip(canvas, t, (P2){0.44f, 0.25f});
    pip(canvas, t, (P2){0.65f, 0.38f});
}

static void die_d8(Canvas* canvas, const Xf* t) {
    static const P2 v[] = {{0, -1}, {0.85f, -0.05f}, {0, 1}, {-0.85f, -0.05f}, {0.1f, 0.12f}};
    static const uint8_t e[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {3, 4}, {4, 1}, {0, 4}, {4, 2}};
    edges(canvas, t, v, e, 8);
}

static void die_d10(Canvas* canvas, const Xf* t) {
    static const P2 v[] = {
        {0, -1},
        {0.95f, -0.15f},
        {0.95f, 0.25f},
        {0, 1},
        {-0.95f, 0.25f},
        {-0.95f, -0.15f},
        {-0.5f, 0.3f}, /* front kite: left */
        {0, 0.55f}, /* front kite: bottom */
        {0.5f, 0.3f}, /* front kite: right */
    };
    static const uint8_t e[][2] = {
        {0, 1},
        {1, 2},
        {2, 3},
        {3, 4},
        {4, 5},
        {5, 0}, /* outline */
        {0, 6},
        {6, 7},
        {7, 8},
        {8, 0}, /* front face */
        {7, 3},
        {6, 4},
        {8, 2}};
    edges(canvas, t, v, e, 13);
}

static void die_d12(Canvas* canvas, const Xf* t) {
    P2 outer[10], inner[5];
    for(int i = 0; i < 10; i++)
        outer[i] = polar(1.0f, -90.0f + 36.0f * i);
    for(int i = 0; i < 5; i++)
        inner[i] = polar(0.55f, -90.0f + 72.0f * i);
    for(int i = 0; i < 10; i++)
        line(canvas, t, outer[i], outer[(i + 1) % 10]);
    for(int i = 0; i < 5; i++) {
        line(canvas, t, inner[i], inner[(i + 1) % 5]);
        line(canvas, t, inner[i], outer[2 * i]);
    }
}

static void die_d20(Canvas* canvas, const Xf* t) {
    P2 o[6], in[3];
    for(int i = 0; i < 6; i++)
        o[i] = polar(1.0f, -90.0f + 60.0f * i);
    for(int i = 0; i < 3; i++)
        in[i] = polar(0.55f, -90.0f + 120.0f * i);
    for(int i = 0; i < 6; i++)
        line(canvas, t, o[i], o[(i + 1) % 6]);
    for(int i = 0; i < 3; i++) {
        line(canvas, t, in[i], in[(i + 1) % 3]);
        /* each inner vertex fans out to the three nearest outer vertices */
        line(canvas, t, in[i], o[(2 * i + 5) % 6]);
        line(canvas, t, in[i], o[2 * i]);
        line(canvas, t, in[i], o[(2 * i + 1) % 6]);
    }
}

static void die_d2(Canvas* canvas, const Xf* t, float rot_deg) {
    /* Atomic coin: rim, inner ring, trefoil */
    canvas_draw_circle(canvas, t->cx, t->cy, t->r);
    canvas_draw_circle(canvas, t->cx, t->cy, t->r * 8 / 10);
    art_trefoil(canvas, t->cx, t->cy, t->r * 6 / 10, rot_deg);
}

void art_die(Canvas* canvas, uint8_t sides, int32_t cx, int32_t cy, int32_t r, float rot_deg) {
    Xf t = {cx, cy, r, cosf(rot_deg * DEG2RAD), sinf(rot_deg * DEG2RAD)};
    switch(sides) {
    case 2:
        die_d2(canvas, &t, rot_deg);
        break;
    case 4:
        die_d4(canvas, &t);
        break;
    case 6:
        die_d6(canvas, &t);
        break;
    case 8:
        die_d8(canvas, &t);
        break;
    case 10:
        die_d10(canvas, &t);
        break;
    case 12:
        die_d12(canvas, &t);
        break;
    case 20:
        die_d20(canvas, &t);
        break;
    case 100: {
        /* Percentile pair: a tens die behind a units die */
        int32_t rr = r * 65 / 100;
        Xf back = {cx - r * 45 / 100, cy - r * 35 / 100, rr, t.c, t.s};
        Xf front = {cx + r * 35 / 100, cy + r * 35 / 100, rr, t.c, t.s};
        die_d10(canvas, &back);
        /* clear the area of the front die so the pair reads as 3D */
        static const P2 hull[] = {
            {0, -1}, {0.95f, -0.15f}, {0.95f, 0.25f}, {0, 1}, {-0.95f, 0.25f}, {-0.95f, -0.15f}};
        canvas_set_color(canvas, ColorWhite);
        fill_convex(canvas, &front, hull, 6);
        canvas_set_color(canvas, ColorBlack);
        die_d10(canvas, &front);
        break;
    }
    default:
        canvas_draw_circle(canvas, cx, cy, r);
        break;
    }
}
