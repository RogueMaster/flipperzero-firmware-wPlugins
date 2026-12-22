// The game's subframes (flipper/fap/gray_planes.h) against the plain rule.
#include <stdio.h>
#include <stdlib.h>
#define FZ_FRAME4
#include "../platform/fz_graymap.h"
#include "../flipper/fap/gray_planes.h"
int main(void) {
    static uint32_t frame[1024], out[256];
    uint8_t* f = (uint8_t*)frame;
    GrayLevel pal[MAX_LEVELS];
    const PixelResponse r = {69, 52};
    const int count = palette_make(pal, 5, &r, 13.28f);
    TileLevel lev[MAX_LEVELS];
    for(int i = 0; i < count; i++)
        lev[i] = (TileLevel){pal[i].k, pal[i].n};
    for(int i = 0; i < 8192; i++)
        fz_frame_put(f, i % 128, i / 128, rand() % count);
    for(int n = 0; n < 120; n++) {
        Tiles tiles;
        tiles_by_phase(tiles, lev, count, n);
        planes_render(out, f, tiles, lev, count);
        for(int y = 0; y < 64; y++)
            for(int x = 0; x < 128; x++) {
                const GrayLevel* g = &pal[fz_frame_get(f, x, y)];
                const int want =
                    level_on(g->k, g->n, tile_step(&lev[g - pal], n) + tile_phase(g->n, x, y));
                if((((uint8_t*)out)[y / 8 * 128 + x] >> (y & 7) & 1) != want)
                    return printf("%d %d %d\n", n, x, y), 1;
            }
    }
    // flat grays: in any subframe the rows are alike, and a pixel is dark k times in n
    for(int l = 0; l < count; l++) {
        memset(f, l * 0x11, FZ_GRAY_BYTES);
        int dark = 0;
        const int n = pal[l].n;
        for(int s = 0; s < n; s++) {
            Tiles tiles;
            tiles_by_phase(tiles, lev, count, s);
            planes_render(out, f, tiles, lev, count);
            int lo = 128, hi = 0;
            for(int y = 0; y < 64; y++) {
                int row = 0;
                for(int x = 0; x < 128; x++)
                    row += ((uint8_t*)out)[y / 8 * 128 + x] >> (y & 7) & 1;
                if(row < lo) lo = row;
                if(row > hi) hi = row;
            }
            if(hi - lo > 1)
                return printf("rows: level %d/%d, %d..%d of 128\n", pal[l].k, n, lo, hi), 1;
            dark += ((uint8_t*)out)[3 * 128 + 77] >> 5 & 1;
        }
        if(dark != pal[l].k) return printf("%d dark in %d/%d\n", dark, pal[l].k, n), 1;
    }
    // every mix of two levels by the dither: the whole never blinks as one
    int worst = 0;
    for(int l = 0; l < count - 1; l++)
        for(int part = 1; part < 16; part++) {
            for(int i = 0; i < 8192; i++)
                fz_frame_put(f, i % 128, i / 128, l + (part > core_bayer[i / 128 & 3][i & 3]));
            int lo = 8192, hi = 0;
            for(int s = 0; s < 60; s++) {
                Tiles tiles;
                tiles_by_phase(tiles, lev, count, s);
                planes_render(out, f, tiles, lev, count);
                int dark = 0;
                for(int i = 0; i < 256; i++)
                    dark += __builtin_popcount(out[i]);
                if(dark < lo) lo = dark;
                if(dark > hi) hi = dark;
            }
            if(hi - lo > worst) worst = hi - lo;
        }
    printf("a flat wall's dark pixels between subframes: %.1f%% apart at worst\n", worst / 81.92);
    if(worst > 8192 / 10) return puts("BLINK"), 1;
    printf("ok: %d levels:", count);
    for(int i = 0; i < count; i++)
        printf(" %d/%d=%.3f", pal[i].k, pal[i].n, pal[i].mean);
    puts("");
}
