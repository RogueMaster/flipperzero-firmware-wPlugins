#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SCREEN_W 64.0f
#define SCREEN_H 128.0f

#define PLAYER_W      10.0f
#define PLAYER_H      10.0f
#define PLATFORM_W    20.0f
#define PLATFORM_H    4.0f
#define MAX_PLATFORMS 16
#define MAX_ENEMIES   4

#define HORIZONTAL_SPEED 55.0f

#define MAX_BULLETS   4
#define BULLET_SPEED  300.0f
#define FIRE_COOLDOWN 0.35f

#define CAMERA_THRESHOLD 48.0f
#define DEATH_MARGIN     8.0f

#define EV_BOUNCE (1u << 0)
#define EV_SPRING (1u << 1)
#define EV_COIN   (1u << 2)
#define EV_STOMP  (1u << 3)
#define EV_DEATH  (1u << 4)
#define EV_SHOT   (1u << 5)
#define EV_KILL   (1u << 6)

typedef struct {
    bool left;
    bool right;
} Input;

typedef enum {
    PlatformKindStatic,
    PlatformKindMoving,
    PlatformKindBreakable,
} PlatformKindTag;

typedef struct {
    PlatformKindTag tag;
    float vel;
    bool broken;
} PlatformKind;

typedef struct {
    float x;
    float y;
    PlatformKind kind;
    bool has_spring;
    float coin_y;
    bool active;
} Platform;

typedef struct {
    float x;
    float y;
    float origin_x;
    float range;
    float vel;
    bool alive;
    uint8_t hp;
} Enemy;

typedef struct {
    float x;
    float y;
    bool active;
} Bullet;

typedef struct {
    float x;
    float y;
    float vy;
    bool alive;
} Player;

typedef struct {
    uint32_t state;
} Xorshift32;

typedef struct {
    Player player;
    Platform platforms[MAX_PLATFORMS];
    Enemy enemies[MAX_ENEMIES];
    float camera_y;
    uint32_t score;
    uint32_t run_coins;
    uint8_t events;
    Bullet bullets[MAX_BULLETS];
    float fire_cd;
    Xorshift32 rng;
    float gen_top_y;
    float gen_last_cx;
    float start_y;
    float min_player_y;
} Game;

void xorshift32_init(Xorshift32* rng, uint32_t seed);
uint32_t xorshift32_next_u32(Xorshift32* rng);
float xorshift32_next_f32(Xorshift32* rng);
float xorshift32_range_f32(Xorshift32* rng, float min, float max);
uint32_t xorshift32_below(Xorshift32* rng, uint32_t n);

void game_init(Game* g, uint32_t seed);
bool game_is_dead(const Game* g);
float game_difficulty(const Game* g);
float game_gravity(const Game* g);
float game_jump_velocity(const Game* g);
float game_spring_velocity(const Game* g);
float game_moving_platform_speed(const Game* g);
float game_enemy_speed(const Game* g);
void game_fire(Game* g);
void game_step(Game* g, Input input, float dt);
bool enemy_armored(const Enemy* e);
bool platform_has_coin(const Platform* p);
