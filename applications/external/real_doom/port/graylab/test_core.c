// The core on a PC: gcc -O2 -o test_core test_core.c && ./test_core
#include <stdio.h>
#include <stdlib.h>
#include "graylab_core.h"

int main(void) {
    const float ms = 1000 / 75.0f;
    const PixelResponse r[] = {{60, 60}, {40, 110}, {110, 40}, {25, 25}};
    for(int i = 0; i < 4; i++) {
        GrayLevel p[MAX_LEVELS];
        const int n = palette_make(p, 5, &r[i], ms);
        float worst = 0, old = 0;
        printf("rise %.0f fall %.0f:", r[i].rise_ms, r[i].fall_ms);
        for(int l = 0; l < n; l++) {
            printf(" %d/%d=%.3f~%.3f", p[l].k, p[l].n, p[l].mean, p[l].ripple);
            if(p[l].ripple > worst) worst = p[l].ripple;
            if(l && p[l].mean <= p[l - 1].mean) return puts("NOT MONOTONE"), 1;
        }
        for(int k = 1; k < 8; k++) {
            GrayLevel l = {k, 8, 0, 0};
            level_simulate(&l, &r[i], ms);
            if(l.ripple > old) old = l.ripple;
        }
        printf("\n  worst ripple %.3f, k/8: %.3f\n", worst, old);
    }
    // the scope's reading of a known pixel, back to its times
    const PixelResponse known[] = {{47, 92}, {80, 120}, {20, 35}, {110, 60}};
    for(int i = 0; i < 4; i++) {
        const float dt = 0.05f, half = 16 * ms;
        const float up = core_exp_neg(dt * 0.6931f / known[i].rise_ms),
                    down = core_exp_neg(dt * 0.6931f / known[i].fall_ms);
        float y = 0, t[2] = {0};
        for(int c = 0; c < 12; c++)
            for(int s = 0; s < 2; s++)
                for(float at = 0; at < half; at += dt) {
                    const float was = y;
                    y = s ? y * down : 1 - (1 - y) * up;
                    if((was - 0.5f) * (y - 0.5f) <= 0) t[s] = at + dt;
                }
        const PixelResponse got = response_solve(t[0], t[1], ms);
        printf(
            "pixel %.0f/%.0f: half dark at %.1f, half light at %.1f -> %.1f/%.1f\n",
            known[i].rise_ms,
            known[i].fall_ms,
            t[0],
            t[1],
            got.rise_ms,
            got.fall_ms);
        if(got.rise_ms / known[i].rise_ms > 1.03f || known[i].rise_ms / got.rise_ms > 1.03f ||
           got.fall_ms / known[i].fall_ms > 1.03f || known[i].fall_ms / got.fall_ms > 1.03f)
            return puts("RESPONSE"), 1;
    }
    // the tree of selections against the plain rule, a pixel at a time
    static GrayFrame f;
    GrayLevel p[MAX_LEVELS];
    const int n = palette_make(p, 5, &r[0], ms);
    static uint8_t lv[64][128];
    for(int y = 0; y < 64; y++)
        for(int x = 0; x < 128; x++)
            frame_put(&f, p, n, x, y, rand() / (float)RAND_MAX);
    for(int y = 0; y < 64; y++)
        for(int x = 0; x < 128; x++)
            for(int b = 0; b < 4; b++)
                lv[y][x] |= (((uint8_t*)f.plane[b])[y / 8 * 128 + x] >> (y & 7) & 1) << b;
    for(unsigned t = 0; t < 120; t++) {
        uint32_t tile[16], out[32];
        tiles_make(tile, p, n, t);
        for(int k = 0; k < 8; k++) {
            page_render(out, &f, tile, k);
            for(int x = 0; x < 128; x++)
                for(int b = 0; b < 8; b++) {
                    const GrayLevel* g = &p[lv[k * 8 + b][x]];
                    const int want = level_on(g->k, g->n, t % g->n + core_bayer[b & 3][x & 3]);
                    if((((uint8_t*)out)[x] >> b & 1) != want)
                        return printf("DIFF t%u x%d y%d\n", t, x, k * 8 + b), 1;
                }
        }
    }
    // a flat gray's mean over the dither: the tone asked for
    for(int i = 0; i <= 10; i++) {
        static GrayFrame g;
        float sum = 0;
        for(int y = 0; y < 4; y++)
            for(int x = 0; x < 4; x++) {
                frame_put(&g, p, n, x, y, i / 10.0f);
                int l = 0;
                for(int b = 0; b < 4; b++)
                    l |= (((uint8_t*)g.plane[b])[x] >> y & 1) << b;
                sum += p[l].mean / 16;
            }
        if(sum - i / 10.0f > 0.02f || i / 10.0f - sum > 0.02f)
            return printf("TONE %d: %.3f\n", i, sum), 1;
    }
    puts("ok: render, tones");
    return 0;
}
