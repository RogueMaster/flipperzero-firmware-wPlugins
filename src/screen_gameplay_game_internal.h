#pragma once

#include "screen_gameplay_game.h"

#define TILE_COUNT (MAP_W * MAP_H)

// Ordered to match Direction: Up, Right, Down, Left.
extern const int8_t NEIGHBOR_DX[4];
extern const int8_t NEIGHBOR_DY[4];

// Dependencies are centralized here so they have one place to be replaced in tests.
typedef uint32_t (*GameRandomFn)(void);
typedef uint32_t (*GameTickFn)(void);

typedef struct {
    GameRandomFn random;
    GameTickFn tick;
} GameDeps;

void game_set_deps(GameDeps deps);
void game_deps_furi_init(void);
uint32_t game_random_below(uint32_t bound);
uint32_t game_now(void);

bool in_bounds(int x, int y);
uint8_t tile_index(int x, int y);
bool near_player(const Game* g, int x, int y);
bool enemy_at(const Game* g, int x, int y, int* idx);
bool trap_at(const Game* g, int x, int y);
bool all_enemies_dead(const Game* g);
void check_level(Game* g);
bool player_can_act(const Game* g);

typedef bool (*GameWalkableFn)(const Game*, int, int, void*);

void game_flood_fill(
    const Game* g,
    int start_x,
    int start_y,
    GameWalkableFn walkable,
    void* ctx,
    uint8_t* dist);
bool tile_walkable(const Game* g, int x, int y, uint8_t mover, bool ignore_enemies);
void build_distance_map(Game* g, uint8_t mover, uint8_t* dist, bool ignore_enemies);
int8_t next_step_dir(Game* g, uint8_t mover, const uint8_t* dist);
bool move_enemy(Game* g, uint8_t index, int8_t step);
void enemy_turn_step(Game* g);

void generate_map(Game* g);
bool game_map_connected(const Game* g);
void game_start_level(Game* g, uint16_t level, uint8_t bombs, uint32_t score);
void game_enemy_counts(
    uint16_t level,
    uint8_t* mushrooms,
    uint8_t* eyes,
    uint8_t* skeletons);

void fx_combo_start(Game* g);
void fx_bomb_start(Game* g);
