#include "screen_gameplay_game_internal.h"
#include <stddef.h>

static bool remove_enemy(Game* g, int x, int y, uint8_t multiplier) {
    int i;
    if (enemy_at(g, x, y, &i)) {
        g->score += (uint32_t)enemy_def(g->enemies[i].type)->score * multiplier;
        g->enemies[i].alive = false;
        return true;
    }

    return false;
}

static void set_player_anim_from(Game* g) {
    g->player_anim.from_x = g->player.x;
    g->player_anim.from_y = g->player.y;
}

static void start_turn_anim(Game* g) {
    g->turn_anim_start = game_now();
    g->player_anim.to_x = g->player.x;
    g->player_anim.to_y = g->player.y;

    for (uint8_t i = 0; i < g->enemy_count; i++) {
        Enemy* e = &g->enemies[i];
        g->enemy_anims[i] = (MoveAnim){
            .from_x = e->x, .from_y = e->y, .to_x = e->x, .to_y = e->y,
        };
    }
}

static void finish_enemy_anim(Game* g) {
    for (uint8_t i = 0; i < g->enemy_count; i++) {
        Enemy* e = &g->enemies[i];
        g->enemy_anims[i].to_x = e->x;
        g->enemy_anims[i].to_y = e->y;
    }
}

// Traps advance at the end of each turn. Entering the lethal phase kills
// anything standing on the trap at that moment, so standing on a blinking
// trap during your turn lets you move away before it fires. Traps are floor
// overlays, so they never affect enemy pathfinding.
static void trap_turn(Game* g) {
    for (uint8_t i = 0; i < g->trap_count; i++) {
        Trap* trap = &g->traps[i];
        trap->phase = (TrapPhase)((trap->phase + 1) % 3);
        if (trap->phase != TrapPhase3) continue;

        if (g->player.alive && g->player.x == trap->x && g->player.y == trap->y) {
            g->player.alive = false;
            g->death_cause = DeathTrap;
        }

        for (uint8_t j = 0; j < g->enemy_count; j++) {
            Enemy* e = &g->enemies[j];
            if (e->alive && e->x == trap->x && e->y == trap->y) e->alive = false;
        }
    }

    check_level(g);
}

static void end_player_turn(Game* g) {
    if (!player_can_act(g)) return;
    trap_turn(g);
}

// Calculate the combo for this turn first; it is the score multiplier for
// every enemy killed by this action, including multi-kill bombs.
static uint8_t update_combo(Game* g, uint8_t kills) {
    if (kills > 0) {
        g->combo++;
        fx_combo_start(g);
        if (g->combo % 4 == 0) {
            g->player.bombs++;
            g->bomb_earned_fx = true;
        }
    } else {
        g->combo = 0;
    }

    return g->combo;
}

static Direction quarter_turn_toward(Direction from, Direction to) {
    uint8_t diff = (uint8_t)(((int)to - (int)from + 4) % 4);
    if (diff == 0 || diff == 1) return (Direction)(((int)from + diff) % 4);
    if (diff == 3) return (Direction)(((int)from + 3) % 4);

    // diff == 2: never flip 180 degrees in one turn, so step clockwise.
    return (Direction)(((int)from + 1) % 4);
}

void enemy_turn_step(Game* g) {
    if (!g->player.alive || g->level_complete) return;

    uint8_t dist[TILE_COUNT];

    for (uint8_t i = 0; i < g->enemy_count; i++) {
        Enemy* e = &g->enemies[i];
        if (!e->alive) continue;

        // Recompute per enemy: enemies that already moved this turn are obstacles.
        build_distance_map(g, i, dist, false);
        int8_t step = next_step_dir(g, i, dist);

        if (step < 0) {
            // Another enemy may block the only route. Retry using walls only.
            build_distance_map(g, i, dist, true);
            step = next_step_dir(g, i, dist);

            // If that route wants to move into an occupied tile, stay put.
            if (step >= 0) {
                int nx = e->x + NEIGHBOR_DX[step];
                int ny = e->y + NEIGHBOR_DY[step];
                if (enemy_at(g, nx, ny, NULL)) step = -1;
            }
        }

        bool will_act = enemy_will_act(e);
        if (e->type == EnemyMushroom) e->cooldown = (uint8_t)(1 - e->cooldown);
        if (!will_act) continue;

        if (e->type == EnemyEyeball) {
            if (step < 0) {
                // No path right now; rotate so the eyeball still acts.
                e->dir = (Direction)((e->dir + 1) % 4);
                continue;
            }
            if ((int8_t)e->dir != step) {
                // Turn at most 90 degrees toward the player; that is this turn's action.
                e->dir = quarter_turn_toward(e->dir, (Direction)step);
                continue;
            }
            // Already facing the path: fall through and move forward.
        }

        if (step < 0) continue;
        if (move_enemy(g, i, step)) return;
    }

    check_level(g);
}

typedef struct {
    int8_t x, y;
} KillTarget;

// One ordering for every player action: combo first, then kills, level check,
// enemy movement, and finally end-of-turn traps.
static void finish_turn(
    Game* g,
    uint8_t kills,
    const KillTarget* targets,
    uint8_t target_count) {
    start_turn_anim(g);
    uint8_t multiplier = update_combo(g, kills);

    for (uint8_t i = 0; i < target_count; i++) {
        remove_enemy(g, targets[i].x, targets[i].y, multiplier);
    }

    check_level(g);
    if (!g->level_complete) enemy_turn_step(g);
    finish_enemy_anim(g);
    end_player_turn(g);
}

void game_player_move(Game* g, Direction direction) {
    if (!player_can_act(g)) return;

    set_player_anim_from(g);
    int nx = g->player.x, ny = g->player.y;
    switch(direction) {
    case DirUp:
        ny--;
        break;
    case DirRight:
        nx++;
        break;
    case DirDown:
        ny++;
        break;
    case DirLeft:
        nx--;
        break;
    default:
        break;
    }

    uint8_t kills = 0;
    if (in_bounds(nx, ny) && g->map[ny][nx] != TileWall) {
        // Attacking is a kill, not a move, so it keeps the combo alive.
        if (enemy_at(g, nx, ny, NULL)) {
            kills = 1;
        } else {
            g->player.x = nx;
            g->player.y = ny;
        }
    }

    KillTarget target = {.x = (int8_t)nx, .y = (int8_t)ny};
    finish_turn(g, kills, &target, kills);
}

void game_wait_turn(Game* g) {
    if (!player_can_act(g)) return;

    set_player_anim_from(g);
    finish_turn(g, 0, NULL, 0);
}

void game_bomb(Game* g) {
    if (g->player.bombs == 0 || !player_can_act(g)) return;

    set_player_anim_from(g);
    g->player.bombs--;
    fx_bomb_start(g);

    // Collect targets first so the combo for this turn can be applied to each one.
    KillTarget targets[8];
    uint8_t target_count = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (dx == 0 && dy == 0) continue;
            int nx = g->player.x + dx;
            int ny = g->player.y + dy;
            if (!in_bounds(nx, ny)) continue;
            if (!enemy_at(g, nx, ny, NULL)) continue;

            targets[target_count++] = (KillTarget){.x = (int8_t)nx, .y = (int8_t)ny};
        }
    }

    finish_turn(g, target_count, targets, target_count);
}
