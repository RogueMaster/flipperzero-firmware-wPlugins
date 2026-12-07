#include "../core/game.h"
#include <stdio.h>
#include <math.h>

static int failures = 0;

#define CHECK(cond, msg)                                         \
    do {                                                         \
        if(!(cond)) {                                            \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
            failures++;                                          \
        }                                                        \
    } while(0)

#define DT (1.0f / 60.0f)

static void steps(Game* g, Input input, int n) {
    for(int i = 0; i < n; i++) {
        game_step(g, input, DT);
    }
}

static void test_initial_state(void) {
    Game g;
    game_init(&g, 1);
    CHECK(g.player.alive, "player alive");
    CHECK(g.platforms[0].active, "platform 0 active");
    int count = 0;
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        if(g.platforms[i].active) count++;
    }
    CHECK(count > 3, "more than 3 platforms initially");
}

static void test_determinism(void) {
    Game a, b;
    game_init(&a, 42);
    game_init(&b, 42);
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        CHECK(a.platforms[i].x == b.platforms[i].x, "same x");
        CHECK(a.platforms[i].y == b.platforms[i].y, "same y");
    }
}

static void test_first_bounce(void) {
    Game g;
    game_init(&g, 7);
    Input input = {false, false};
    int bounces = 0;
    for(int i = 0; i < 600; i++) {
        game_step(&g, input, DT);
        if(g.events & EV_BOUNCE) bounces++;
    }
    CHECK(bounces > 0, "at least one bounce");
}

static void test_autopilot(void) {
    Game g;
    game_init(&g, 123);
    uint32_t max_score = 0;
    int target = -1;
    float prev_vy = 0.0f;
    for(int step = 0; step < 30000; step++) {
        if(prev_vy > 0.0f && g.player.vy < 0.0f) {
            target = -1;
        }
        prev_vy = g.player.vy;
        if(target >= 0) {
            Platform tp = g.platforms[target];
            if(!tp.active || tp.kind.tag == PlatformKindBreakable || g.player.y - tp.y > 15.0f) {
                target = -1;
            }
        }
        if(target < 0) {
            float best_dy = 1e30f;
            for(int i = 0; i < MAX_PLATFORMS; i++) {
                Platform* pl = &g.platforms[i];
                if(!pl->active || pl->kind.tag == PlatformKindBreakable) continue;
                float dy = pl->y - g.player.y;
                float reach = fabsf(game_jump_velocity(&g)) * 0.85f;
                if(dy < -2.0f && dy > -reach && fabsf(dy) < best_dy) {
                    best_dy = fabsf(dy);
                    target = i;
                }
            }
            if(target < 0) {
                float bd = 1e30f;
                for(int i = 0; i < MAX_PLATFORMS; i++) {
                    Platform* pl = &g.platforms[i];
                    if(!pl->active || pl->kind.tag == PlatformKindBreakable) continue;
                    float dy = pl->y - g.player.y;
                    if(dy > 0.0f && dy < bd) {
                        bd = dy;
                        target = i;
                    }
                }
            }
        }
        Input input = {false, false};
        if(target >= 0) {
            Platform* pl = &g.platforms[target];
            float t = pl->x + PLATFORM_W / 2.0f;
            float dx = t - g.player.x;
            if(dx > SCREEN_W / 2.0f) {
                dx -= SCREEN_W;
            } else if(dx < -SCREEN_W / 2.0f) {
                dx += SCREEN_W;
            }
            input.left = dx < -1.0f;
            input.right = dx > 1.0f;
        }
        game_step(&g, input, DT);
        if(g.score > max_score) max_score = g.score;
        if(game_is_dead(&g)) break;
    }
    printf("autopilot max_score: %u\n", max_score);
    CHECK(max_score > 40, "autopilot scored too little");
}

static void test_death_without_platforms(void) {
    Game g;
    game_init(&g, 1);
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        g.platforms[i].active = false;
    }
    Input input = {false, false};
    steps(&g, input, 800);
    CHECK(game_is_dead(&g), "death eventually without platforms");
}

static void test_generation_keeps_ahead(void) {
    Game g;
    game_init(&g, 7);
    Input input = {false, false};
    steps(&g, input, 1200);
    float topmost = 1e30f;
    for(int i = 0; i < MAX_PLATFORMS; i++) {
        if(g.platforms[i].active && g.platforms[i].y < topmost) {
            topmost = g.platforms[i].y;
        }
    }
    CHECK(topmost < g.camera_y, "generation keeps ahead");
}

int main(void) {
    test_initial_state();
    test_determinism();
    test_first_bounce();
    test_autopilot();
    test_death_without_platforms();
    test_generation_keeps_ahead();
    if(failures == 0) {
        printf("ALL C CORE TESTS PASSED\n");
        return 0;
    }
    printf("%d FAILURES\n", failures);
    return 1;
}
