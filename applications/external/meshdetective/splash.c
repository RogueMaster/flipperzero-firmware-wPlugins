#include "splash.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

/* where the M stands, and where the glass stops */
#define CENTER_X 64.0f
#define CENTER_Y 29.0f

#define SLIDE_START 300
#define SLIDE_END   1000
#define GROW_END    1700 /* then hold the last picture */

/* The M is a small mesh: five nodes joined by four lines. Units are pixels at zoom 1. */
static const float nodes[5][2] = {{-6, 6}, {-6, -6}, {0, 1}, {6, -6}, {6, 6}};
#define LINE_RADIUS 0.75f
#define NODE_RADIUS 1.6f

static bool in_m(float x, float y) {
    if(fabsf(x) > 8 || fabsf(y) > 8) return false;
    for(int i = 0; i < 5; i++) {
        float px = x - nodes[i][0], py = y - nodes[i][1];
        if(px * px + py * py <= NODE_RADIUS * NODE_RADIUS) return true;
        if(i == 4) break;
        float dx = nodes[i + 1][0] - nodes[i][0], dy = nodes[i + 1][1] - nodes[i][1];
        float along = (px * dx + py * dy) / (dx * dx + dy * dy);
        if(along < 0 || along > 1) continue;
        px -= along * dx;
        py -= along * dy;
        if(px * px + py * py <= LINE_RADIUS * LINE_RADIUS) return true;
    }
    return false;
}

/* 0 to 1 between two moments, slow at both ends. */
static float progress(uint32_t ms, uint32_t start, uint32_t end) {
    if(ms <= start) return 0;
    if(ms >= end) return 1;
    float t = (float)(ms - start) / (end - start);
    return t * t * (3 - 2 * t);
}

void splash_render(uint8_t* xbm, uint32_t ms) {
    float slide = progress(ms, SLIDE_START, SLIDE_END);
    float grow = progress(ms, SLIDE_END, GROW_END);
    float glass_x = CENTER_X + 84 * (1 - slide);
    float glass_y = CENTER_Y + 24 * (1 - slide);
    float radius = 15 + 12 * grow;
    float zoom = 1.3f + 1.0f * grow;
    float rim = 1.5f + grow;
    float handle_half = 1.5f + 1.5f * grow;
    float handle_end = radius * 1.9f;

    memset(xbm, 0, SPLASH_BYTES);
    for(int row = 0; row < SPLASH_HEIGHT; row++) {
        for(int col = 0; col < SPLASH_WIDTH; col++) {
            float x = col + 0.5f, y = row + 0.5f;
            float dx = x - glass_x, dy = y - glass_y;
            float d2 = dx * dx + dy * dy;
            bool on;
            if(d2 < (radius - rim) * (radius - rim)) { /* through the glass */
                on = in_m((glass_x + dx / zoom) - CENTER_X, (glass_y + dy / zoom) - CENTER_Y);
            } else if(d2 <= radius * radius) {
                on = true;
            } else {
                /* the handle points to the lower right; the M beside the glass is not enlarged */
                float along = (dx + dy) * 0.7071f, across = (dx - dy) * 0.7071f;
                on = (along > 0 && along < handle_end && fabsf(across) <= handle_half) ||
                     in_m(x - CENTER_X, y - CENTER_Y);
            }
            if(on) xbm[row * (SPLASH_WIDTH / 8) + col / 8] |= 1 << (col % 8);
        }
    }
}
