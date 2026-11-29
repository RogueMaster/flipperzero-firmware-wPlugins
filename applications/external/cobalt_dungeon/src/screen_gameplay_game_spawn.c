#include "screen_gameplay_game_internal.h"
#include <stddef.h>

#define MAX_LEVEL 80

static uint8_t level_enemy_total(uint16_t level) {
    if(level <= 12) return 6;
    if(level <= 28) return 7;
    if(level <= 41) return 8;
    if(level <= 53) return 9;
    if(level <= 64) return 10;
    if(level <= 74) return 11;
    return 12;
}

void game_enemy_counts(uint16_t level, uint8_t* mushrooms, uint8_t* eyes, uint8_t* skeletons) {
    if(level < 1) level = 1;
    if(level > MAX_LEVEL) level = MAX_LEVEL;

    if(level <= 1) {
        *mushrooms = 6;
        *eyes = 0;
        *skeletons = 0;
        return;
    }

    if(level <= 2) {
        *mushrooms = 5;
        *eyes = 1;
        *skeletons = 0;
        return;
    }

    if(level == MAX_LEVEL) {
        *mushrooms = 0;
        *eyes = 0;
        *skeletons = 12;
        return;
    }

    if(level == MAX_LEVEL - 1) {
        *mushrooms = 0;
        *eyes = 1;
        *skeletons = 11;
        return;
    }

    uint8_t remaining = (uint8_t)(level_enemy_total(level) - 3);
    uint16_t progress = (uint16_t)(level - 1);
    uint16_t reverse_progress = (uint16_t)(MAX_LEVEL - level);

    // Integer form of the original quadratic weights. The common denominator
    // cancels out, so this needs no floating-point math in a FAP.
    uint32_t weights[3] = {
        (uint32_t)reverse_progress * reverse_progress,
        2u * (uint32_t)progress * reverse_progress,
        (uint32_t)progress * progress,
    };
    uint32_t weight_sum = weights[0] + weights[1] + weights[2];

    uint32_t numerators[3];
    uint8_t counts[3];
    uint32_t fractions[3];
    for(uint8_t i = 0; i < 3; i++) {
        numerators[i] = (uint32_t)remaining * weights[i];
        counts[i] = (uint8_t)(numerators[i] / weight_sum);
        fractions[i] = numerators[i] % weight_sum;
    }

    bool awarded[3] = {false, false, false};
    uint8_t allocated = (uint8_t)(counts[0] + counts[1] + counts[2]);
    while(allocated < remaining) {
        uint8_t best = 0;
        while(awarded[best])
            best++;

        for(uint8_t i = 1; i < 3; i++) {
            if(!awarded[i] && fractions[i] > fractions[best]) best = i;
        }

        counts[best]++;
        awarded[best] = true;
        allocated++;
    }

    *mushrooms = (uint8_t)(counts[0] + 1);
    *eyes = (uint8_t)(counts[1] + 1);
    *skeletons = (uint8_t)(counts[2] + 1);
}

static uint8_t build_enemy_types(uint16_t level, EnemyType* types) {
    uint8_t mushrooms, eyes, skeletons;
    game_enemy_counts(level, &mushrooms, &eyes, &skeletons);

    uint8_t count = (uint8_t)(mushrooms + eyes + skeletons);
    if(count > MAX_ENEMIES) count = MAX_ENEMIES;

    uint8_t index = 0;
    for(uint8_t i = 0; i < mushrooms && index < count; i++)
        types[index++] = EnemyMushroom;
    for(uint8_t i = 0; i < eyes && index < count; i++)
        types[index++] = EnemyEyeball;
    for(uint8_t i = 0; i < skeletons && index < count; i++)
        types[index++] = EnemySkeleton;

    // Shuffle so each level mixes the available types instead of grouping them.
    for(uint8_t i = count; i > 1; i--) {
        uint8_t j = (uint8_t)game_random_below(i);
        EnemyType tmp = types[i - 1];
        types[i - 1] = types[j];
        types[j] = tmp;
    }

    return count;
}

static void spawn_enemies(Game* g) {
    uint8_t candidates[TILE_COUNT];
    uint8_t candidate_count = 0;

    for(int y = 1; y < MAP_H - 1; y++) {
        for(int x = 1; x < MAP_W - 1; x++) {
            if(g->map[y][x] != TileFloor) continue;
            if(near_player(g, x, y)) continue;
            if(enemy_at(g, x, y, NULL)) continue;

            candidates[candidate_count++] = tile_index(x, y);
        }
    }

    EnemyType types[MAX_ENEMIES];
    uint8_t count = build_enemy_types(g->level, types);

    uint8_t spawned = 0;
    while(spawned < count && candidate_count > 0) {
        uint8_t pick = (uint8_t)game_random_below(candidate_count);
        uint8_t tile = candidates[pick];
        candidates[pick] = candidates[--candidate_count];

        int x = tile % MAP_W;
        int y = tile / MAP_W;
        EnemyType type = types[spawned];
        uint8_t cooldown = (type == EnemyMushroom) ? (uint8_t)game_random_below(2) : 0;

        g->enemies[spawned] = (Enemy){
            .x = (int8_t)x,
            .y = (int8_t)y,
            .type = type,
            .dir = (type == EnemyEyeball) ? (Direction)game_random_below(4) :
                                            (Direction)(spawned % 4),
            .cooldown = cooldown,
            .alive = true,
        };
        spawned++;
    }

    g->enemy_count = spawned;
}

static void spawn_traps(Game* g) {
    uint8_t spawned = 0;
    for(uint16_t attempts = 0; spawned < TRAP_COUNT && attempts < TILE_COUNT; attempts++) {
        int x = 1 + (int)game_random_below(MAP_W - 2);
        int y = 1 + (int)game_random_below(MAP_H - 2);

        if(g->map[y][x] != TileFloor) continue;
        if(x == g->player.x && y == g->player.y) continue;
        if(enemy_at(g, x, y, NULL)) continue;
        if(trap_at(g, x, y)) continue;

        g->traps[spawned] = (Trap){
            .x = (int8_t)x,
            .y = (int8_t)y,
            .phase = (TrapPhase)game_random_below(3),
        };
        spawned++;
    }

    g->trap_count = spawned;
}

void game_start_level(Game* g, uint16_t level, uint8_t bombs, uint32_t score) {
    *g = (Game){0};
    g->level = level;
    g->score = score;
    g->player = (Player){
        .x = (int8_t)(1 + (int)game_random_below(MAP_W - 2)),
        .y = (int8_t)(1 + (int)game_random_below(MAP_H - 2)),
        .bombs = bombs,
        .alive = true,
    };

    generate_map(g);
    spawn_enemies(g);
    spawn_traps(g);
}

void game_init(Game* g) {
    game_start_level(g, 1, 3, 0);
}

void game_next_level(Game* g) {
    if(!g->level_complete) return;

    game_start_level(g, g->level + 1, g->player.bombs, g->score);
}
