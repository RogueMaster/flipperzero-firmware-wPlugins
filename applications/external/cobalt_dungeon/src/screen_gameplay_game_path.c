#include "screen_gameplay_game_internal.h"
#include <stddef.h>

const int8_t NEIGHBOR_DX[4] = {0, 1, 0, -1};
const int8_t NEIGHBOR_DY[4] = {-1, 0, 1, 0};

_Static_assert(TILE_COUNT <= UINT8_MAX, "BFS queue indices must fit in uint8_t");

bool in_bounds(int x, int y) {
    return x >= 0 && x < MAP_W && y >= 0 && y < MAP_H;
}

uint8_t tile_index(int x, int y) {
    return (uint8_t)(y * MAP_W + x);
}

bool near_player(const Game* g, int x, int y) {
    return x >= g->player.x - 1 && x <= g->player.x + 1 && y >= g->player.y - 1 &&
           y <= g->player.y + 1;
}

bool enemy_at(const Game* g, int x, int y, int* idx) {
    for (uint8_t i = 0; i < g->enemy_count; i++) {
        if (g->enemies[i].alive && g->enemies[i].x == x && g->enemies[i].y == y) {
            if (idx) *idx = i;
            return true;
        }
    }

    return false;
}

bool trap_at(const Game* g, int x, int y) {
    for (uint8_t i = 0; i < g->trap_count; i++) {
        if (g->traps[i].x == x && g->traps[i].y == y) return true;
    }

    return false;
}

// Fills dist with step counts from the player. Unreachable tiles stay UINT8_MAX,
// so the same result doubles as a visited set for connectivity checks.
void game_flood_fill(
    const Game* g,
    int start_x,
    int start_y,
    GameWalkableFn walkable,
    void* ctx,
    uint8_t* dist) {
    for (int i = 0; i < TILE_COUNT; i++) {
        dist[i] = UINT8_MAX;
    }

    uint8_t queue[TILE_COUNT];
    uint8_t head = 0, tail = 0;
    uint8_t start = tile_index(start_x, start_y);
    dist[start] = 0;
    queue[tail++] = start;

    while (head < tail) {
        uint8_t current = queue[head++];
        int x = current % MAP_W;
        int y = current / MAP_W;
        uint8_t next_dist = (uint8_t)(dist[current] + 1);

        for (int d = 0; d < 4; d++) {
            int nx = x + NEIGHBOR_DX[d];
            int ny = y + NEIGHBOR_DY[d];
            if (!in_bounds(nx, ny)) continue;
            if (!walkable(g, nx, ny, ctx)) continue;

            uint8_t next = tile_index(nx, ny);
            if (dist[next] != UINT8_MAX) continue;

            dist[next] = next_dist;
            queue[tail++] = next;
        }
    }
}

bool tile_walkable(const Game* g, int x, int y, uint8_t mover, bool ignore_enemies) {
    if (!in_bounds(x, y)) return false;

    // A bad spawn can leave the mover on a wall; allow it to step back out.
    const Enemy* moving = &g->enemies[mover];
    if (x == moving->x && y == moving->y) return true;

    if (g->map[y][x] == TileWall) return false;

    if (!ignore_enemies) {
        int idx = -1;
        if (enemy_at(g, x, y, &idx) && idx != mover) return false;
    }

    return true;
}

typedef struct {
    uint8_t mover;
    bool ignore_enemies;
} PathWalkContext;

static bool path_walkable(const Game* g, int x, int y, void* ctx) {
    const PathWalkContext* path = ctx;
    return tile_walkable(g, x, y, path->mover, path->ignore_enemies);
}

void build_distance_map(Game* g, uint8_t mover, uint8_t* dist, bool ignore_enemies) {
    PathWalkContext ctx = {.mover = mover, .ignore_enemies = ignore_enemies};
    game_flood_fill(g, g->player.x, g->player.y, path_walkable, &ctx, dist);
}

int8_t next_step_dir(Game* g, uint8_t mover, const uint8_t* dist) {
    Enemy* e = &g->enemies[mover];
    uint8_t current = dist[tile_index(e->x, e->y)];
    if (current == UINT8_MAX || current == 0) return -1;

    for (int d = 0; d < 4; d++) {
        int nx = e->x + NEIGHBOR_DX[d];
        int ny = e->y + NEIGHBOR_DY[d];
        if (!in_bounds(nx, ny)) continue;
        if (dist[tile_index(nx, ny)] < current) return (int8_t)d;
    }

    return -1;
}

bool move_enemy(Game* g, uint8_t index, int8_t step) {
    Enemy* e = &g->enemies[index];
    e->dir = (Direction)step;
    int nx = e->x + NEIGHBOR_DX[step];
    int ny = e->y + NEIGHBOR_DY[step];

    if (nx == g->player.x && ny == g->player.y) {
        g->player.alive = false;
        g->death_cause = enemy_def(e->type)->death_cause;
        return true;
    }

    e->x = (int8_t)nx;
    e->y = (int8_t)ny;
    return false;
}
