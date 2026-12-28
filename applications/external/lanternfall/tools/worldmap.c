// Writes the island (256x256 tile kinds) and the six dungeon maps for a seed, for tools/worldmap.py.
// cc -O2 -I. tools/worldmap.c world.c -o /tmp/wm && /tmp/wm SEED | python3 tools/worldmap.py out.png
#include <stdio.h>
#include <stdlib.h>
#include "../game.h"
int main(int c, char** v) {
    uint32_t seed = c > 1 ? strtoul(v[1], 0, 0) : 1;
    for(int y = 0; y < WORLD; y++)
        for(int x = 0; x < WORLD; x++)
            putchar(world_tile(seed, x, y));
    for(int d = 0; d < N_DOOR; d++) {
        dun_build(seed, d);
        for(int y = 0; y < DUN_H; y++)
            for(int x = 0; x < DUN_W; x++)
                putchar(dun_tile(x, y));
    }
    fprintf(
        stderr, "seed %u sound %d villages %d\n", seed, world_sound(seed), world_villages(seed));
    return 0;
}
