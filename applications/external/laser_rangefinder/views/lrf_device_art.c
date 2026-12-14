/* Uniform single-pixel silhouette based on the user's supplied reference.
 * Maintain the drawing coordinates below directly; no generator is needed. */
#include "lrf_device_art.h"
#include <math.h>
static void line(Canvas* c, int x, int y, bool flat, int u, int v, int a, int b) {
    if(flat)
        canvas_draw_line(c, x + 25 - v, y + u, x + 25 - b, y + a);
    else
        canvas_draw_line(c, x + u, y + v, x + a, y + b);
}
static void outline(Canvas* c, int x, int y, bool flat, const int points[][2], unsigned count) {
    for(unsigned i = 1; i < count; ++i)
        line(c, x, y, flat, points[i - 1][0], points[i - 1][1], points[i][0], points[i][1]);
}
static void draw_device(Canvas* c, int x, int y, bool flat, bool show_beam) {
    /* Flipper: sloped nose, screen, directional ring, return key and lower shell. */
    const int body[][2] = {
        {0, 13}, {9, 2}, {51, 2}, {59, 12}, {59, 24}, {55, 28}, {9, 28}, {0, 21}, {0, 13}};
    const int screen[][2] = {
        {14, 5}, {35, 5}, {36, 6}, {36, 16}, {35, 17}, {14, 17}, {13, 16}, {13, 6}, {14, 5}};
    const int pad[][2] = {
        {44, 4}, {47, 4}, {51, 8}, {51, 11}, {47, 15}, {44, 15}, {40, 11}, {40, 8}, {44, 4}};
    const int center[][2] = {
        {45, 8}, {47, 8}, {48, 9}, {48, 11}, {47, 12}, {45, 12}, {44, 11}, {44, 9}, {45, 8}};
    const int back[][2] = {{55, 14}, {57, 16}, {55, 18}, {53, 16}, {55, 14}};
    if(show_beam) {
        outline(c, x, y, flat, body, sizeof(body) / sizeof(body[0]));
    } else {
        /* The module occludes the top deck; do not draw that edge through its head.
         * Keep the module's own closed lower contour below. */
        for(unsigned i = 1; i < sizeof(body) / sizeof(body[0]); ++i) {
            if(i == 2) continue;
            line(c, x, y, flat, body[i - 1][0], body[i - 1][1], body[i][0], body[i][1]);
        }
    }
    outline(c, x, y, flat, screen, sizeof(screen) / sizeof(screen[0]));
    outline(c, x, y, flat, pad, sizeof(pad) / sizeof(pad[0]));
    outline(c, x, y, flat, center, sizeof(center) / sizeof(center[0]));
    outline(c, x, y, flat, back, sizeof(back) / sizeof(back[0]));
    /* One continuous ranging enclosure, with a raised head and three vents. */
    const int shell[][2] = {
        {0, -5},
        {3, -7},
        {8, -7},
        {10, -5},
        {48, -5},
        {51, -3},
        {51, 1},
        {50, 2},
        {10, 2},
        {8, 4},
        {3, 4},
        {0, 2},
        {0, -5}};
    /* Tail ends at u=51, exactly the right edge of the top deck.
     * Lower enclosure seam v=2 rests on that deck, without a floating gap. */
    for(unsigned i = 1; i < sizeof(shell) / sizeof(shell[0]); ++i)
        line(c, x, y, flat, shell[i - 1][0], shell[i - 1][1], shell[i][0], shell[i][1]);
    const int details[][4] = {
        {3, -8, 3, 1},
        {42, -5, 40, -3},
        {46, -5, 44, -3},
        {50, -5, 48, -3},
        {0, 16, 7, 23},
        {7, 23, 57, 23},
        {8, 7, 5, 11},
        {6, 15, 11, 19},
        {14, 21, 17, 21},
        {23, 21, 26, 21},
        {32, 21, 35, 21},
        {43, 26, 48, 26},
        {-9, -4, -2, -4},
        {-9, -4, -6, -7},
        {-9, -4, -6, -1}};
    for(unsigned i = 0; i < sizeof(details) / sizeof(details[0]); ++i) {
        if(!show_beam && i >= 12) continue;
        bool module = i < 4 || i >= 12;
        /* Retract the head and beam only; keep the tail and vents fixed. */
        int du = (i >= 1 && i <= 3) ? -8 : 0, dv = module ? 2 : 0;
        line(
            c,
            x,
            y,
            flat,
            details[i][0] + du,
            details[i][1] + dv,
            details[i][2] + du,
            details[i][3] + dv);
    }
}
void lrf_draw_device(Canvas* c, int x, int y, bool flat) {
    draw_device(c, x, y, flat, true);
}

/* Mini inclinometer inside the Flipper screen: a reference line and a bubble
 * that slides with pitch. Landscape uses a vertical line with horizontal travel;
 * portrait uses a horizontal line with vertical travel. 1 deg per pixel. */
static void draw_screen_level(Canvas* c, int x, int y, bool flat, float pitch_deg) {
    int cx, cy, half, limit;
    if(flat) {
        cx = x + 14;
        cy = y + 24;
        half = 5;
        limit = 7;
    } else {
        cx = x + 24;
        cy = y + 11;
        half = 4;
        limit = 8;
    }
    int offset = (int)lroundf(pitch_deg);
    if(offset > limit) offset = limit;
    if(offset < -limit) offset = -limit;
    if(flat) {
        canvas_draw_line(c, cx - half, cy, cx + half, cy);
        canvas_draw_circle(c, cx, cy - offset, 2);
    } else {
        canvas_draw_line(c, cx, cy - half, cx, cy + half);
        canvas_draw_circle(c, cx - offset, cy, 2);
    }
}

void lrf_draw_device_height(Canvas* c, int x, int y, bool flat, float pitch_deg) {
    draw_device(c, x, y, flat, true);
    draw_screen_level(c, x, y, flat, pitch_deg);
}
void lrf_draw_device_about(Canvas* c, int x, int y) {
    /* Portrait About has room for the complete shell, without an offscreen beam. */
    draw_device(c, x, y, false, false);
}
