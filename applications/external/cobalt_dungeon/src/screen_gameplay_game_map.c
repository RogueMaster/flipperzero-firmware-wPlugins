#include "screen_gameplay_game_internal.h"
#include <stddef.h>

static bool floor_walkable(const Game* g, int x, int y, void* ctx) {
    (void)ctx;
    return g->map[y][x] == TileFloor;
}

bool game_map_connected(const Game* g) {
    uint8_t seen[TILE_COUNT];
    game_flood_fill(g, g->player.x, g->player.y, floor_walkable, NULL, seen);

    for(int y = 0; y < MAP_H; y++) {
        for(int x = 0; x < MAP_W; x++) {
            if(g->map[y][x] == TileFloor && seen[tile_index(x, y)] == UINT8_MAX) return false;
        }
    }

    return true;
}

void generate_map(Game* g) {
    for(int y = 0; y < MAP_H; y++) {
        for(int x = 0; x < MAP_W; x++) {
            g->map[y][x] = (x == 0 || y == 0 || x == MAP_W - 1 || y == MAP_H - 1) ? TileWall :
                                                                                    TileFloor;
        }
    }

    for(int attempt = 0; attempt < 16; attempt++) {
        for(int y = 1; y < MAP_H - 1; y++) {
            for(int x = 1; x < MAP_W - 1; x++) {
                g->map[y][x] = TileFloor;
            }
        }

        uint8_t wall_count = (uint8_t)(8 + game_random_below(7));
        for(uint8_t placed = 0; placed < wall_count;) {
            int x = 1 + (int)game_random_below(MAP_W - 2);
            int y = 1 + (int)game_random_below(MAP_H - 2);
            if(near_player(g, x, y) || g->map[y][x] == TileWall) continue;

            g->map[y][x] = TileWall;
            placed++;
        }

        if(game_map_connected(g)) return;
    }

    // Fallback: keep the border but drop interior walls if no layout connected.
    for(int y = 1; y < MAP_H - 1; y++) {
        for(int x = 1; x < MAP_W - 1; x++) {
            g->map[y][x] = TileFloor;
        }
    }
}
