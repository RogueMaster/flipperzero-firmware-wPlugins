#include <stdio.h>
#include <string.h>
#include "high_scores.h"
#include "screen_gameplay_game_internal.h"

static int failures;

#define CHECK(condition)                                                         \
    do {                                                                         \
        if(!(condition)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            failures++;                                                          \
        }                                                                        \
    } while(0)

static uint32_t rng_state;

static uint32_t test_random(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static uint32_t test_tick(void) {
    static uint32_t tick;
    tick += 10;
    return tick;
}

static uint32_t anim_tick_value;

static uint32_t anim_tick(void) {
    return anim_tick_value;
}

static Game open_game(void) {
    Game g = {0};
    g.level = 1;
    g.player = (Player){.x = 2, .y = 2, .bombs = 3, .alive = true};

    for(int y = 0; y < MAP_H; y++) {
        for(int x = 0; x < MAP_W; x++) {
            bool border = (x == 0 || y == 0 || x == MAP_W - 1 || y == MAP_H - 1);
            g.map[y][x] = border ? TileWall : TileFloor;
        }
    }

    return g;
}

static void test_combo_multiplier(void) {
    Game g = open_game();
    g.combo = 1;
    g.player.bombs = 1;
    g.enemies[0] = (Enemy){.x = 1, .y = 2, .type = EnemyMushroom, .alive = true};
    g.enemies[1] = (Enemy){.x = 3, .y = 2, .type = EnemySkeleton, .alive = true};
    g.enemy_count = 2;

    game_bomb(&g);

    // Combo 1 becomes 2 before scoring, so both kills are multiplied by 2.
    CHECK(g.combo == 2);
    CHECK(g.score == (1u + 3u) * 2u);
    CHECK(g.player.bombs == 0);
    CHECK(g.level_complete);

    Game wait_game = open_game();
    wait_game.combo = 3;
    game_wait_turn(&wait_game);
    CHECK(wait_game.combo == 0);
}

static void test_turn_animation(void) {
    anim_tick_value = 1000;
    game_set_deps((GameDeps){.random = test_random, .tick = anim_tick});

    Game g = open_game();
    g.enemies[0] = (Enemy){.x = 14, .y = 5, .type = EnemySkeleton, .alive = true};
    g.enemy_count = 1;

    game_player_move(&g, DirRight);

    CHECK(g.turn_anim_start == 1000);
    CHECK(g.player_anim.from_x == 2);
    CHECK(g.player_anim.from_y == 2);
    CHECK(g.player_anim.to_x == 3);
    CHECK(g.player_anim.to_y == 2);
    CHECK(g.enemy_anims[0].from_x == 14);
    CHECK(g.enemy_anims[0].from_y == 5);
    CHECK(g.enemy_anims[0].to_x == g.enemies[0].x);
    CHECK(g.enemy_anims[0].to_y == g.enemies[0].y);

    Game attack = open_game();
    attack.enemies[0] = (Enemy){.x = 3, .y = 2, .type = EnemyMushroom, .alive = true};
    attack.enemy_count = 1;
    game_player_move(&attack, DirRight);
    CHECK(attack.player_anim.from_x == 2);
    CHECK(attack.player_anim.from_y == 2);
    CHECK(attack.player_anim.to_x == 2);
    CHECK(attack.player_anim.to_y == 2);

    game_set_deps((GameDeps){.random = test_random, .tick = test_tick});
}

static void test_traps(void) {
    Game g = open_game();
    g.traps[0] = (Trap){.x = 2, .y = 2, .phase = TrapPhase2};
    g.trap_count = 1;
    g.enemies[0] = (Enemy){.x = 14, .y = 5, .type = EnemySkeleton, .alive = true};
    g.enemy_count = 1;

    game_wait_turn(&g);

    CHECK(!g.player.alive);
    CHECK(g.death_cause == DeathTrap);
    CHECK(g.traps[0].phase == TrapPhase3);

    Game enemy_game = open_game();
    enemy_game.traps[0] = (Trap){.x = 5, .y = 2, .phase = TrapPhase2};
    enemy_game.trap_count = 1;
    enemy_game.enemies[0] =
        (Enemy){.x = 5, .y = 2, .type = EnemyMushroom, .cooldown = 1, .alive = true};
    enemy_game.enemy_count = 1;

    game_wait_turn(&enemy_game);

    CHECK(!enemy_game.enemies[0].alive);
    CHECK(enemy_game.player.alive);
    CHECK(enemy_game.level_complete);
}

static void test_pathfinding(void) {
    Game g = open_game();
    for(int y = 1; y < MAP_H - 1; y++) {
        for(int x = 1; x < MAP_W - 1; x++) {
            g.map[y][x] = TileWall;
        }
    }
    g.map[1][1] = TileFloor;
    g.map[1][2] = TileFloor;
    g.map[1][3] = TileFloor;
    g.player.x = 3;
    g.player.y = 1;

    g.enemies[0] = (Enemy){.x = 1, .y = 1, .type = EnemySkeleton, .alive = true};
    g.enemies[1] = (Enemy){.x = 2, .y = 1, .type = EnemyMushroom, .cooldown = 1, .alive = true};
    g.enemy_count = 2;

    uint8_t dist[TILE_COUNT];
    build_distance_map(&g, 0, dist, false);
    CHECK(dist[tile_index(2, 1)] == UINT8_MAX);
    CHECK(next_step_dir(&g, 0, dist) == -1);

    build_distance_map(&g, 0, dist, true);
    CHECK(dist[tile_index(2, 1)] == 1);
    CHECK(next_step_dir(&g, 0, dist) == DirRight);

    enemy_turn_step(&g);

    // The wall-only route points into the blocked enemy, so the mover waits.
    CHECK(g.enemies[0].x == 1);
    CHECK(g.enemies[0].y == 1);
    CHECK(g.enemies[1].cooldown == 0);
}

static void test_map_generation(void) {
    rng_state = 12345;
    for(int iteration = 0; iteration < 50; iteration++) {
        Game g;
        game_init(&g);

        CHECK(game_map_connected(&g));
        CHECK(g.map[g.player.y][g.player.x] == TileFloor);
        CHECK(g.enemy_count > 0);

        for(uint8_t i = 0; i < g.enemy_count; i++) {
            CHECK(!near_player(&g, g.enemies[i].x, g.enemies[i].y));
        }

        for(uint8_t i = 0; i < g.trap_count; i++) {
            Trap* trap = &g.traps[i];
            CHECK(!(trap->x == g.player.x && trap->y == g.player.y));
            for(uint8_t j = 0; j < g.enemy_count; j++) {
                CHECK(!(trap->x == g.enemies[j].x && trap->y == g.enemies[j].y));
            }
        }
    }
}

static void test_enemy_counts(void) {
    uint8_t mushrooms, eyes, skeletons;

    game_enemy_counts(1, &mushrooms, &eyes, &skeletons);
    CHECK(mushrooms == 6);
    CHECK(eyes == 0);
    CHECK(skeletons == 0);

    game_enemy_counts(80, &mushrooms, &eyes, &skeletons);
    CHECK(mushrooms == 0);
    CHECK(eyes == 0);
    CHECK(skeletons == 12);

    for(uint16_t level = 1; level <= 80; level++) {
        game_enemy_counts(level, &mushrooms, &eyes, &skeletons);
        uint8_t total = (uint8_t)(mushrooms + eyes + skeletons);
        CHECK(total >= 6);
        CHECK(total <= MAX_ENEMIES);
        CHECK(mushrooms <= MAX_ENEMIES);
        CHECK(eyes <= MAX_ENEMIES);
        CHECK(skeletons <= MAX_ENEMIES);
    }
}

static void test_high_scores(void) {
    HighScoreTable table;
    high_scores_clear(&table);

    CHECK(high_scores_add(&table, "ABC", 100, 3, DeathMushroom));
    CHECK(high_scores_add(&table, "DEF", 300, 7, DeathSkeleton));
    CHECK(high_scores_add(&table, "GHI", 200, 12, DeathTrap));
    CHECK(!high_scores_add(&table, "XYZ", 0, 1, DeathQuit));
    CHECK(table.count == 3);
    CHECK(!high_scores_qualifies(&table, 0));
    CHECK(high_scores_qualifies(&table, 1));
    CHECK(strcmp(table.entries[0].initials, "DEF") == 0);
    CHECK(table.entries[0].score == 300);
    CHECK(table.entries[0].level == 7);
    CHECK(table.entries[0].cause == DeathSkeleton);
    CHECK(strcmp(table.entries[1].initials, "GHI") == 0);

    uint8_t buffer[HIGH_SCORES_SERIALIZED_SIZE];
    uint16_t length = high_scores_serialize(&table, buffer, sizeof(buffer));
    CHECK(length > 0);

    HighScoreTable restored;
    high_scores_clear(&restored);
    CHECK(high_scores_deserialize(&restored, buffer, length));
    CHECK(restored.count == 3);
    CHECK(strcmp(restored.entries[1].initials, "GHI") == 0);
    CHECK(restored.entries[1].score == 200);
    CHECK(restored.entries[1].level == 12);
    CHECK(restored.entries[1].cause == DeathTrap);

    // Legacy version 1 records should still load with sensible defaults.
    uint8_t legacy[64] = {
        0xCD,
        1,
        1,
        0,
        'A',
        'B',
        'C',
        0x64,
        0,
        0,
        0,
    };
    HighScoreTable from_legacy;
    high_scores_clear(&from_legacy);
    CHECK(high_scores_deserialize(&from_legacy, legacy, sizeof(legacy)));
    CHECK(from_legacy.count == 1);
    CHECK(from_legacy.entries[0].score == 100);
    CHECK(from_legacy.entries[0].level == 1);
    CHECK(from_legacy.entries[0].cause == DeathNone);

    buffer[0] = 0;
    CHECK(!high_scores_deserialize(&restored, buffer, length));

    HighScoreTable top_ten;
    high_scores_clear(&top_ten);
    for(uint32_t score = 1; score <= 15; score++) {
        CHECK(high_scores_add(&top_ten, "AAA", score, 1, DeathQuit));
    }
    CHECK(top_ten.count == MAX_SCORES);
    CHECK(top_ten.entries[0].score == 15);
    CHECK(top_ten.entries[MAX_SCORES - 1].score == 6);
    CHECK(!high_scores_qualifies(&top_ten, 5));
    CHECK(high_scores_qualifies(&top_ten, 6));
    CHECK(high_scores_add(&top_ten, "TIE", 6, 2, DeathTrap));
    CHECK(top_ten.count == MAX_SCORES);
    CHECK(strcmp(top_ten.entries[MAX_SCORES - 1].initials, "TIE") == 0);
}

int main(void) {
    game_set_deps((GameDeps){.random = test_random, .tick = test_tick});

    test_combo_multiplier();
    test_turn_animation();
    test_traps();
    test_pathfinding();
    test_map_generation();
    test_enemy_counts();
    test_high_scores();

    if(failures > 0) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }

    printf("All host tests passed\n");
    return 0;
}
