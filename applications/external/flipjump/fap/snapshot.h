#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "core/game.h"

#define SCENE_MENU      0
#define SCENE_PLAYING   1
#define SCENE_GAME_OVER 2
#define SCENE_SHOP      3
#define SCENE_SETTINGS  4
#define SCENE_PAUSE     5

typedef struct {
    float x;
    float y;
    uint8_t kind;
    bool has_spring;
    bool has_coin;
} SnapPlatform;

typedef struct {
    float x;
    float y;
    bool armored;
} SnapEnemy;

typedef struct {
    float x;
    float y;
} SnapBullet;

typedef struct {
    uint8_t scene;
    float player_x;
    float player_y;
    uint32_t score;
    uint32_t high_score;
    uint32_t run_coins;
    uint32_t coins_total;
    SnapPlatform platforms[MAX_PLATFORMS];
    int platform_count;
    SnapEnemy enemies[MAX_ENEMIES];
    int enemy_count;
    SnapBullet bullets[MAX_BULLETS];
    int bullet_count;
    int32_t shop_scroll;
    uint8_t menu_cursor;
    uint32_t skin_owned;
    uint8_t skin_selected;
    bool sound_on;
    bool vibro_on;
    bool new_record;
    uint32_t anim;
} Snapshot;
