#include "screen_gameplay_game.h"
#include "screen_gameplay_game_internal.h"

static const EnemyDef ENEMY_DEFS[EnemyTypeCount] = {
    [EnemyMushroom] = {"MUSHROOM", 1, DeathMushroom},
    [EnemyEyeball] = {"EYEBALL", 2, DeathEyeball},
    [EnemySkeleton] = {"SKELETON", 3, DeathSkeleton},
};

static const char* const DEATH_CAUSE_LABELS[DeathCauseCount] = {
    [DeathNone] = "UNKNOWN",
    [DeathMushroom] = "MUSHROOM",
    [DeathSkeleton] = "SKELETON",
    [DeathEyeball] = "EYEBALL",
    [DeathTrap] = "SPIKE TRAP",
    [DeathQuit] = "QUIT",
};

// Safe before a platform or test installs real dependencies.
static uint32_t fallback_random(void) {
    return 0;
}

static uint32_t fallback_tick(void) {
    return 0;
}

static GameDeps game_deps = {.random = fallback_random, .tick = fallback_tick};

void game_set_deps(GameDeps deps) {
    if (deps.random && deps.tick) game_deps = deps;
}

uint32_t game_random_below(uint32_t bound) {
    return game_deps.random() % bound;
}

uint32_t game_now(void) {
    return game_deps.tick();
}

const EnemyDef* enemy_def(EnemyType type) {
    if ((unsigned)type >= EnemyTypeCount) return &ENEMY_DEFS[EnemyMushroom];
    return &ENEMY_DEFS[type];
}

const char* death_cause_label(DeathCause cause) {
    if ((unsigned)cause >= DeathCauseCount) return DEATH_CAUSE_LABELS[DeathNone];
    return DEATH_CAUSE_LABELS[cause];
}

bool enemy_will_act(const Enemy* enemy) {
    if (!enemy->alive) return false;
    if (enemy->type == EnemyMushroom) return enemy->cooldown == 0;
    return true;
}

bool all_enemies_dead(const Game* g) {
    for (uint8_t i = 0; i < g->enemy_count; i++) {
        if (g->enemies[i].alive) return false;
    }

    return true;
}

void check_level(Game* g) {
    if (all_enemies_dead(g)) g->level_complete = true;
}

bool player_can_act(const Game* g) {
    return g->player.alive && !g->level_complete;
}

void game_quit(Game* g) {
    if (g->player.alive) {
        g->death_cause = DeathQuit;
        g->player.alive = false;
    }
}

bool game_is_over(const Game* g) {
    return !g->player.alive;
}
