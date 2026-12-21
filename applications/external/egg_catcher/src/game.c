#include "game.h"
#include <string.h>

static void aim(Game* g) {
    if(g->manual) return;
    for(unsigned i = 0; i < g->count; i++) {
        if(g->eggs[i].right == g->right) {
            g->high = g->eggs[i].high;
            return;
        }
    }
}

static void spawn(Game* g) {
    g->seed = g->seed * 1664525u + 1013904223u;
    g->eggs[g->count++] = (Egg){.right = g->seed >> 31, .high = (g->seed >> 30) & 1};
    // Even at full speed only four eggs can be in flight.
    g->countdown = 54 - (g->streak < 30 ? g->streak : 30);
    aim(g);
}

void game_init(Game* g, uint32_t seed, bool manual) {
    *g = (Game){.seed = seed, .manual = manual};
    spawn(g);
}

static void check_hold(Game* g, uint32_t now) {
    if(g->holding && now - g->pressed_at >= HoldMs) {
        g->menu = true;
        g->draft = g->manual;
        g->holding = false;
    }
}

void game_input(Game* g, Button button, bool pressed, uint32_t now) {
    check_hold(g, now);
    if(!pressed) {
        if(button == Ok) g->holding = false;
        return;
    }
    if(button == Back) {
        g->quit = true;
    } else if(g->menu) {
        if(button == Up || button == Down || button == Left || button == Right) {
            g->draft = !g->draft;
        } else if(button == Ok) {
            g->manual = g->draft;
            g->menu = false;
            aim(g);
        }
    } else if(button == Ok) {
        g->holding = true;
        g->pressed_at = now;
    } else if(!g->holding) {
        if(button == Left || button == Right) g->right = button == Right;
        if(g->manual && (button == Up || button == Down)) g->high = button == Up;
        aim(g);
    }
}

Result game_tick(Game* g, uint32_t now) {
    check_hold(g, now);
    if(g->menu || g->holding) return Quiet;
    if(g->flash) g->flash--;
    for(unsigned i = 0; i < g->count; i++)
        g->eggs[i].age++;
    Result result = Quiet;
    if(g->count && g->eggs[0].age >= Travel) {
        Egg egg = g->eggs[0];
        if(egg.right == g->right && egg.high == g->high) {
            result = Catch;
            g->score++;
            g->streak++;
        } else {
            result = Hatch;
            g->streak = 0;
        }
        g->last = result;
        g->last_right = egg.right;
        g->flash = 14;
        g->count--;
        memmove(g->eggs, g->eggs + 1, g->count * sizeof(Egg));
        aim(g);
    }
    if(--g->countdown == 0) spawn(g);
    return result;
}
