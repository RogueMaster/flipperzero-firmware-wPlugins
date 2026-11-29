#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MAP_W        17
#define MAP_H        8
#define MAX_ENEMIES  12
#define MAX_TRAPS    6
#define TRAP_COUNT   3
#define TURN_ANIM_MS 100

typedef enum {
    EnemyMushroom,
    EnemyEyeball,
    EnemySkeleton,
    EnemyTypeCount,
} EnemyType;
typedef enum {
    DirUp,
    DirRight,
    DirDown,
    DirLeft
} Direction;
typedef enum {
    TileFloor,
    TileWall
} Tile;
typedef enum {
    TrapPhase1,
    TrapPhase2,
    TrapPhase3
} TrapPhase;

typedef enum {
    DeathNone,
    DeathMushroom,
    DeathSkeleton,
    DeathEyeball,
    DeathTrap,
    DeathQuit,
    DeathCauseCount,
} DeathCause;

typedef struct {
    const char* label;
    uint8_t score;
    DeathCause death_cause;
} EnemyDef;

typedef struct {
    int8_t x, y;
    EnemyType type;
    Direction dir;
    uint8_t cooldown;
    bool alive;
} Enemy;

typedef struct {
    int8_t x, y;
    uint8_t bombs;
    bool alive;
} Player;

typedef struct {
    int8_t x, y;
    TrapPhase phase;
} Trap;

typedef struct {
    int8_t from_x, from_y;
    int8_t to_x, to_y;
} MoveAnim;

typedef struct {
    Tile map[MAP_H][MAP_W];
    Player player;
    Enemy enemies[MAX_ENEMIES];
    uint8_t enemy_count;
    Trap traps[MAX_TRAPS];
    uint8_t trap_count;
    uint16_t level;
    uint32_t score;
    uint8_t combo;
    uint32_t combo_fx_start;
    int8_t bomb_fx_x;
    int8_t bomb_fx_y;
    uint32_t bomb_fx_start;
    bool bomb_fx_active;
    bool bomb_earned_fx;
    uint32_t turn_anim_start;
    MoveAnim player_anim;
    MoveAnim enemy_anims[MAX_ENEMIES];
    bool level_complete;
    DeathCause death_cause;
} Game;

bool enemy_will_act(const Enemy* enemy);
const EnemyDef* enemy_def(EnemyType type);
const char* death_cause_label(DeathCause cause);

void game_init(Game* game);
void game_player_move(Game* game, Direction direction);
void game_wait_turn(Game* game);
void game_bomb(Game* game);
void game_next_level(Game* game);
void game_quit(Game* game);
bool game_is_over(const Game* game);
