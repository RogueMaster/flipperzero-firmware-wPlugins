#include "game.h"
#include <float.h>
#include <math.h>

#define DIFFICULTY_SCALE 1500.0f
#define GRAVITY_BASE     260.0f
#define GRAVITY_SLOPE    90.0f
#define JUMP_BASE        160.0f
#define JUMP_SLOPE       34.0f
#define SPRING_BASE      280.0f
#define SPRING_SLOPE     56.0f

static float sqrt32(float x) {
    if(x <= 0.0f) {
        return 0.0f;
    }
    float y = x;
    for(int i = 0; i < 12; i++) {
        y = (y + x / y) * 0.5f;
    }
    return y;
}

static float minf(float a, float b) {
    return a < b ? a : b;
}

static float maxf(float a, float b) {
    return a > b ? a : b;
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

void xorshift32_init(Xorshift32* rng, uint32_t seed) {
    rng->state = seed == 0 ? 0x9E3779B9u : seed;
}

uint32_t xorshift32_next_u32(Xorshift32* rng) {
    uint32_t x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return x;
}

float xorshift32_next_f32(Xorshift32* rng) {
    return (float)(xorshift32_next_u32(rng) >> 8) / (float)(1u << 24);
}

float xorshift32_range_f32(Xorshift32* rng, float min, float max) {
    return min + xorshift32_next_f32(rng) * (max - min);
}

uint32_t xorshift32_below(Xorshift32* rng, uint32_t n) {
    return xorshift32_next_u32(rng) % n;
}

bool enemy_armored(const Enemy* e) {
    return e->hp > 1;
}

bool platform_has_coin(const Platform* p) {
    return p->coin_y < FLT_MAX;
}

static float input_axis(Input input) {
    if(input.left && !input.right) {
        return -1.0f;
    }
    if(!input.left && input.right) {
        return 1.0f;
    }
    return 0.0f;
}

bool game_is_dead(const Game* g) {
    return !g->player.alive;
}

float game_difficulty(const Game* g) {
    return (float)g->score / DIFFICULTY_SCALE;
}

float game_gravity(const Game* g) {
    return GRAVITY_BASE + GRAVITY_SLOPE * game_difficulty(g);
}

float game_jump_velocity(const Game* g) {
    return -(JUMP_BASE + JUMP_SLOPE * game_difficulty(g));
}

float game_spring_velocity(const Game* g) {
    return -(SPRING_BASE + SPRING_SLOPE * game_difficulty(g));
}

float game_moving_platform_speed(const Game* g) {
    return 22.0f + 6.0f * game_difficulty(g);
}

float game_enemy_speed(const Game* g) {
    return 14.0f + 5.0f * game_difficulty(g);
}

void game_fire(Game* g) {
    if(g->fire_cd > 0.0f || !g->player.alive) {
        return;
    }
    for(int i = 0; i < MAX_BULLETS; i++) {
        if(!g->bullets[i].active) {
            g->bullets[i].x = g->player.x;
            g->bullets[i].y = g->player.y;
            g->bullets[i].active = true;
            g->fire_cd = FIRE_COOLDOWN;
            g->events |= EV_SHOT;
            return;
        }
    }
}

static bool spawn_platform(Game* g);

static void generate_up_to(Game* g, float target_top) {
    while(g->gen_top_y > target_top) {
        if(!spawn_platform(g)) {
            break;
        }
    }
}

void game_init(Game* g, uint32_t seed) {
    xorshift32_init(&g->rng, seed);
    float start_y = 0.0f;
    g->player.x = SCREEN_W / 2.0f;
    g->player.y = start_y - 40.0f;
    g->player.vy = 0.0f;
    g->player.alive = true;
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        g->platforms[i].x = 0.0f;
        g->platforms[i].y = 0.0f;
        g->platforms[i].kind.tag = PlatformKindStatic;
        g->platforms[i].kind.vel = 0.0f;
        g->platforms[i].kind.broken = false;
        g->platforms[i].has_spring = false;
        g->platforms[i].coin_y = 0.0f;
        g->platforms[i].active = false;
    }
    for(int i = 0; i < MAX_ENEMIES; i++) {
        g->enemies[i].x = 0.0f;
        g->enemies[i].y = 0.0f;
        g->enemies[i].origin_x = 0.0f;
        g->enemies[i].range = 0.0f;
        g->enemies[i].vel = 0.0f;
        g->enemies[i].alive = false;
        g->enemies[i].hp = 1;
    }
    for(int i = 0; i < MAX_BULLETS; i++) {
        g->bullets[i].x = 0.0f;
        g->bullets[i].y = 0.0f;
        g->bullets[i].active = false;
    }
    g->fire_cd = 0.0f;
    g->camera_y = -SCREEN_H;
    g->score = 0;
    g->run_coins = 0;
    g->events = 0;
    g->gen_top_y = 0.0f;
    g->gen_last_cx = SCREEN_W / 2.0f;
    g->start_y = start_y;
    g->min_player_y = start_y;

    g->platforms[0].x = SCREEN_W / 2.0f - PLATFORM_W / 2.0f;
    g->platforms[0].y = start_y;
    g->platforms[0].kind.tag = PlatformKindStatic;
    g->platforms[0].has_spring = false;
    g->platforms[0].coin_y = FLT_MAX;
    g->platforms[0].active = true;
    g->gen_top_y = start_y;
    generate_up_to(g, start_y - 2.0f * SCREEN_H);
    g->camera_y = g->player.y - CAMERA_THRESHOLD;
}

void game_step(Game* g, Input input, float dt) {
    if(!g->player.alive) {
        return;
    }
    g->events = 0;
    if(g->fire_cd > 0.0f) {
        g->fire_cd -= dt;
    }

    g->player.x += input_axis(input) * HORIZONTAL_SPEED * dt;
    float half = PLAYER_W / 2.0f;
    float span = SCREEN_W + PLAYER_W;
    if(g->player.x < -half) {
        g->player.x += span;
    } else if(g->player.x > SCREEN_W + half) {
        g->player.x -= span;
    }

    float prev_bottom = g->player.y + PLAYER_H;
    g->player.vy += game_gravity(g) * dt;
    g->player.y += g->player.vy * dt;
    float new_bottom = g->player.y + PLAYER_H;

    for(int i = 0; i < MAX_PLATFORMS; i++) {
        Platform* p = &g->platforms[i];
        if(!p->active) {
            continue;
        }
        if(p->kind.tag == PlatformKindBreakable && p->kind.broken) {
            p->y += 220.0f * dt;
            if(p->y > g->camera_y + SCREEN_H + 20.0f) {
                p->active = false;
            }
        }
        if(p->kind.tag == PlatformKindMoving) {
            p->x += p->kind.vel * dt;
            if(p->x <= 0.0f) {
                p->x = 0.0f;
                p->kind.vel = fabsf(p->kind.vel);
            } else if(p->x >= SCREEN_W - PLATFORM_W) {
                p->x = SCREEN_W - PLATFORM_W;
                p->kind.vel = -fabsf(p->kind.vel);
            }
        }
    }

    for(int i = 0; i < MAX_ENEMIES; i++) {
        Enemy* e = &g->enemies[i];
        if(!e->alive) {
            continue;
        }
        e->x += e->vel * dt;
        if(e->x > e->origin_x + e->range) {
            e->x = e->origin_x + e->range;
            e->vel = -fabsf(e->vel);
        } else if(e->x < e->origin_x - e->range) {
            e->x = e->origin_x - e->range;
            e->vel = fabsf(e->vel);
        }
    }

    if(g->player.vy > 0.0f) {
        float px0 = g->player.x - PLAYER_W / 2.0f;
        float px1 = g->player.x + PLAYER_W / 2.0f;
        for(int pi = 0; pi < MAX_PLATFORMS; pi++) {
            Platform p = g->platforms[pi];
            if(!p.active || (p.kind.tag == PlatformKindBreakable && p.kind.broken)) {
                continue;
            }
            float top = p.y;
            if(!(prev_bottom <= top && new_bottom >= top)) {
                continue;
            }
            bool horiz = (px0 < p.x + PLATFORM_W && px1 > p.x) ||
                         (px0 - SCREEN_W < p.x + PLATFORM_W && px1 - SCREEN_W > p.x) ||
                         (px0 + SCREEN_W < p.x + PLATFORM_W && px1 + SCREEN_W > p.x);
            if(!horiz) {
                continue;
            }
            g->player.y = top - PLAYER_H;
            bool spring_hit = false;
            if(p.has_spring) {
                float scx = p.x + PLATFORM_W / 2.0f;
                float dx = fabsf(g->player.x - scx);
                if(dx > SCREEN_W / 2.0f) {
                    dx = SCREEN_W - dx;
                }
                spring_hit = dx < PLAYER_W / 2.0f + 3.0f;
            }
            if(spring_hit) {
                g->events |= EV_SPRING;
                g->player.vy = game_spring_velocity(g);
            } else {
                g->events |= EV_BOUNCE;
                g->player.vy = game_jump_velocity(g);
            }
            if(g->platforms[pi].kind.tag == PlatformKindBreakable) {
                g->platforms[pi].kind.broken = true;
            }
            break;
        }
    }

    float pxc = g->player.x;
    float pyc = g->player.y + PLAYER_H / 2.0f;
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        Platform* p = &g->platforms[i];
        if(!p->active || !platform_has_coin(p)) {
            continue;
        }
        float cx = p->x + PLATFORM_W / 2.0f;
        float cy = p->coin_y;
        float dx = pxc - cx;
        float dy = pyc - cy;
        if(dx > SCREEN_W / 2.0f) {
            dx -= SCREEN_W;
        } else if(dx < -SCREEN_W / 2.0f) {
            dx += SCREEN_W;
        }
        if(dx * dx + dy * dy < 12.0f * 12.0f) {
            p->coin_y = FLT_MAX;
            g->run_coins += 1;
            g->events |= EV_COIN;
        }
    }

    for(int bi = 0; bi < MAX_BULLETS; bi++) {
        if(!g->bullets[bi].active) {
            continue;
        }
        g->bullets[bi].y -= BULLET_SPEED * dt;
        if(g->bullets[bi].y < g->camera_y - 16.0f) {
            g->bullets[bi].active = false;
            continue;
        }
        float bx = g->bullets[bi].x;
        float by = g->bullets[bi].y;
        for(int ei = 0; ei < MAX_ENEMIES; ei++) {
            Enemy e = g->enemies[ei];
            if(!e.alive) {
                continue;
            }
            float dx = fabsf(bx - e.x);
            if(dx > SCREEN_W / 2.0f) {
                dx = SCREEN_W - dx;
            }
            if(dx < 7.0f && by > e.y - 7.0f && by < e.y + 7.0f) {
                g->bullets[bi].active = false;
                uint8_t hp = g->enemies[ei].hp > 0 ? g->enemies[ei].hp - 1 : 0;
                g->enemies[ei].hp = hp;
                if(hp == 0) {
                    g->enemies[ei].alive = false;
                    g->run_coins += enemy_armored(&e) ? 4 : 1;
                    g->events |= EV_KILL;
                } else {
                    g->events |= EV_STOMP;
                }
                break;
            }
        }
    }

    float px = g->player.x;
    float py = g->player.y;
    float pvy = g->player.vy;
    float px0 = px - PLAYER_W / 2.0f;
    float px1 = px + PLAYER_W / 2.0f;
    float py0 = py;
    float py1 = py + PLAYER_H;
    for(int ei = 0; ei < MAX_ENEMIES; ei++) {
        Enemy e = g->enemies[ei];
        if(!e.alive) {
            continue;
        }
        float ex0 = e.x - 7.0f;
        float ex1 = e.x + 7.0f;
        float ey0 = e.y - 7.0f;
        float ey1 = e.y + 7.0f;
        bool horiz = (px0 < ex1 && px1 > ex0) || (px0 - SCREEN_W < ex1 && px1 - SCREEN_W > ex0) ||
                     (px0 + SCREEN_W < ex1 && px1 + SCREEN_W > ex0);
        if(!horiz || py1 < ey0 || py0 > ey1) {
            continue;
        }
        if(pvy > 0.0f && prev_bottom <= ey0 + 2.0f) {
            uint8_t hp = g->enemies[ei].hp > 0 ? g->enemies[ei].hp - 1 : 0;
            g->enemies[ei].hp = hp;
            if(hp == 0) {
                g->enemies[ei].alive = false;
                g->run_coins += enemy_armored(&e) ? 4 : 2;
            }
            g->player.y = ey0 - PLAYER_H;
            g->player.vy = game_jump_velocity(g);
            g->events |= EV_STOMP;
        } else {
            g->player.alive = false;
            g->events |= EV_DEATH;
            return;
        }
    }

    float target = g->player.y - CAMERA_THRESHOLD;
    if(target < g->camera_y) {
        g->camera_y = target;
    }

    if(g->player.y < g->min_player_y) {
        g->min_player_y = g->player.y;
    }
    float h = g->start_y - g->min_player_y;
    if(h > 0.0f) {
        g->score = (uint32_t)(h / 10.0f);
    }

    generate_up_to(g, g->camera_y - SCREEN_H);
    float bottom = g->camera_y + SCREEN_H + DEATH_MARGIN * 2.0f;
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        if(g->platforms[i].active && g->platforms[i].y > bottom) {
            g->platforms[i].active = false;
        }
    }
    for(int i = 0; i < MAX_ENEMIES; i++) {
        if(g->enemies[i].alive && g->enemies[i].y > bottom) {
            g->enemies[i].alive = false;
        }
    }

    if(g->player.y - g->camera_y > SCREEN_H + DEATH_MARGIN) {
        g->player.alive = false;
        g->events |= EV_DEATH;
    }
}

static bool spawn_platform(Game* g) {
    float diff = game_difficulty(g);
    float move_speed = game_moving_platform_speed(g);
    float enemy_speed = game_enemy_speed(g);
    int slot = -1;
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        if(!g->platforms[i].active) {
            slot = i;
            break;
        }
    }
    if(slot < 0) {
        return false;
    }

    float gap = xorshift32_range_f32(&g->rng, 26.0f + 2.0f * diff, 34.0f + 4.5f * diff);
    float y = g->gen_top_y - gap;

    float v = JUMP_BASE + JUMP_SLOPE * diff;
    float grav = GRAVITY_BASE + GRAVITY_SLOPE * diff;
    float disc = maxf(v * v - 2.0f * grav * gap, 0.0f);
    float t_air = (v + sqrt32(disc)) / grav;
    float dx_max = minf(HORIZONTAL_SPEED * t_air * 0.55f, 28.0f);
    float dx = xorshift32_range_f32(&g->rng, -dx_max, dx_max);
    float cx = g->gen_last_cx + dx;
    if(cx < 0.0f) {
        cx += SCREEN_W;
    } else if(cx >= SCREEN_W) {
        cx -= SCREEN_W;
    }
    cx = clampf(cx, PLATFORM_W / 2.0f, SCREEN_W - PLATFORM_W / 2.0f);
    float x = cx - PLATFORM_W / 2.0f;

    float roll = xorshift32_next_f32(&g->rng);
    float moving_p = minf(0.05f + 0.15f * diff, 0.40f);
    float break_p = minf(0.05f + 0.12f * diff, 0.35f);
    PlatformKind kind;
    kind.vel = 0.0f;
    kind.broken = false;
    if(roll < moving_p) {
        float dir = xorshift32_below(&g->rng, 2) == 0 ? 1.0f : -1.0f;
        kind.tag = PlatformKindMoving;
        kind.vel = dir * move_speed;
    } else if(roll < moving_p + break_p) {
        kind.tag = PlatformKindBreakable;
        kind.broken = false;
    } else {
        kind.tag = PlatformKindStatic;
    }

    bool has_spring = (kind.tag == PlatformKindStatic || kind.tag == PlatformKindMoving) &&
                      xorshift32_next_f32(&g->rng) < 0.08f;

    float coin_y;
    if(!has_spring && xorshift32_next_f32(&g->rng) < 0.22f) {
        coin_y = y - 9.0f;
    } else {
        coin_y = FLT_MAX;
    }

    g->platforms[slot].x = x;
    g->platforms[slot].y = y;
    g->platforms[slot].kind = kind;
    g->platforms[slot].has_spring = has_spring;
    g->platforms[slot].coin_y = coin_y;
    g->platforms[slot].active = true;
    g->gen_last_cx = x + PLATFORM_W / 2.0f;

    if(g->score > 150) {
        int max_alive = 1 + (int)diff;
        if(max_alive > MAX_ENEMIES) {
            max_alive = MAX_ENEMIES;
        }
        int alive_now = 0;
        for(int i = 0; i < MAX_ENEMIES; i++) {
            if(g->enemies[i].alive) {
                alive_now++;
            }
        }
        float enemy_p = minf(0.03f + 0.04f * diff, 0.15f);
        if(alive_now < max_alive && xorshift32_next_f32(&g->rng) < enemy_p) {
            float range = xorshift32_range_f32(&g->rng, 6.0f, 14.0f);
            float dir = xorshift32_below(&g->rng, 2) == 0 ? 1.0f : -1.0f;
            float armor_p = 0.0f;
            if(g->score > 300) {
                armor_p = minf((float)(g->score - 300) / 3000.0f, 0.4f);
            }
            uint8_t hp = xorshift32_next_f32(&g->rng) < armor_p ? 2 : 1;
            for(int i = 0; i < MAX_ENEMIES; i++) {
                if(!g->enemies[i].alive) {
                    g->enemies[i].x = x + PLATFORM_W / 2.0f;
                    g->enemies[i].y = y - 8.0f;
                    g->enemies[i].origin_x = x + PLATFORM_W / 2.0f;
                    g->enemies[i].range = range;
                    g->enemies[i].vel = dir * enemy_speed;
                    g->enemies[i].alive = true;
                    g->enemies[i].hp = hp;
                    break;
                }
            }
        }
    }

    g->gen_top_y = y;
    return true;
}
